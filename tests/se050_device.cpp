#include "se050_applet.hpp"
#include "se050_t1_peer.hpp"
#include "element_steps.hpp"
#include "se050_rotation.hpp"
#include <type_traits>

namespace {
static_assert(!std::is_constructible<Link,DeviceKeys&,Control&,const Se050Registration&>::value,
	"authentication requires the protected registry");
struct Test {
	const Byte* fixture;
	DeviceKeys keys;
	Control control;
	Source source;
	Peer port;
	explicit Test(const Byte* input):fixture(input){
		CHECK(startDevice(input,keys,control));
		source.secret.assign(input+SealedBytes,input+SealedBytes+16);
		port.selected=profile().version;
	}
	void registration(){
		const auto& record=control.registration;
		Se050Registration sealed;
		SecretBuffer<16> clear;
		auto rng=[&](Byte* out,std::size_t n){
			CHECK(n==12); std::copy_n(record.image.bytes.begin()+33,n,out); return true;
		};
		auto protect=[&](){ return Link::protect(keys,sealed,record.identity,record.version,clear,rng); };
		CHECK(!protect());
		std::copy_n(source.secret.begin(),16,clear.data());
		auto bad=record.identity; ++bad.board[0];
		CHECK(!Link::protect(keys,sealed,bad,record.version,clear,rng));
		CHECK(!Link::protect(keys,sealed,record.identity,record.version,clear,[](Byte*,std::size_t){ return false; }));
		CHECK(sealed==Se050Registration{} && protect() && sealed==record && !protect());
	}
	// 同じ個体根・同じ公開識別子で別の通信鍵を封印しても、正本を上書きできない。
	void replacement(){
		const auto original=control.registration;
		Se050Registration other;
		SecretBuffer<16> secret;
		const auto random=fresh(16);
		std::copy_n(random.data(),16,secret.data());
		const auto scope=elementScope(fixture);
		Nonces nonces;
		CHECK(Link::protect(keys,other,original.identity,original.version,secret,nonces) && !(other==original));
		Protection auth(keys,scope,nonces);
		ElementFlash flash;
		ElementChannel remote;
		Registry first(flash,auth,remote,scope,{{1}},original.identity);
		CHECK(first.enroll(original,[&](const auto& r){ return control.current(r); }));
		control.registration=other;
		Registry swapped(flash,auth,remote,scope,{{2}},original.identity);
		CHECK(!swapped.enroll(other,[&](const auto& r){ return control.current(r); }));
		Registry active(flash,auth,remote,scope,{{3}},original.identity);
		Registry stale(flash,auth,remote,scope,{{4}},original.identity);
		CHECK(active.open() && stale.open());
		Se050T1Element<Peer> access(port);
		bool started=false;
		auto rng=[&](Byte*,std::size_t){ started=true; return false; };
		auto deny=[](auto&){ CHECK(false); return false; };
		CHECK(!active.evaluate(access,control,rng,deny) && !started && !port.frames);
		control.registration=original;
		// 最新性を失ったインスタンスからは、通信の開始や乱数の取得を許さない。
		const auto last=remote.head;
		++remote.head.revision;
		CHECK(!stale.evaluate(access,control,rng,deny) && !started && !port.frames);
		remote.head=last;
		CHECK(!stale.evaluate(access,control,rng,deny) && !started && !port.frames);
		const auto entropy=fresh(24);
		auto ok=[&](Byte* out,std::size_t n){
			CHECK(n==entropy.size()); std::copy_n(entropy.begin(),n,out); return true;
		};
		Applet app(source);
		port.session=[&](const Bytes& request){ ++app.transfers; return app.evaluate(request); };
		CHECK(active.evaluate(access,control,ok,[&](auto& channel){
			Se050Capacity capacity;
			return !active.evaluate(access,control,rng,deny) && !started && channel.probe(capacity);
		}));
		CHECK(!started && port.frames && port.halted);
	}
	void revokeBeforeCommit(unsigned at){
		const auto scope=elementScope(fixture);
		Nonces nonces;
		Protection auth(keys,scope,nonces);
		ElementFlash flash;
		ElementChannel remote;
		remote.revoke=&control.enabled; remote.revokeAt=at;
		Registry reg(flash,auth,remote,scope,{{1}},profile().identity);
		CHECK(reg.enroll(control.registration,[&](const auto& r){ return control.current(r); }));
		Applet app(source);
		port.session=[&](const Bytes& request){ ++app.transfers; return app.evaluate(request); };
		Se050T1Element<Peer> access(port);
		Authority policy;
		const auto random=fresh(24);
		auto rng=[&](Byte* out,std::size_t n){
			CHECK(n==random.size()); std::copy_n(random.begin(),n,out); return true;
		};
		CHECK(!reg.evaluate(access,control,rng,[&](auto& channel){
			return exerciseRegistered(channel,policy,reg,remote);
		}));
		CHECK(!control.enabled && remote.head.revision==at-1 && port.halted &&
			app.wire.generateCount==(at>2?1u:0u) && app.wire.deleteCount==(at>4?1u:0u));
	}
	bool run(Se050Registration record,unsigned revoke=0,unsigned fault=0){
		Applet app(source);
		Authority authority;
		Se050T1Element<Peer> access(port);
		unsigned calls=0;
		const auto random=fresh(24);
		auto rng=[&](Byte* data,std::size_t n){
			CHECK(!calls++ && n==24);
			std::copy_n(random.data(),n,data);
			if(fault==2){ std::fill_n(data,16,0); }
			if(fault==3){ std::fill_n(data+16,8,0); }
			if(fault==4){ keys.stop(); }
			return fault!=1;
		};
		port.session=[&](const Bytes& request){
			++app.transfers;
			Bytes response=app.evaluate(request);
			if(revoke==app.transfers){
				if(fault==5){ keys.stop(); }
				else{ control.enabled=false; }
			}
			return response;
		};
		const bool ok=useRegistered(keys,control,record,fixture,access,authority,rng);
		if(ok){
			CHECK(app.transfers==17 && calls==1 && app.context.size()==16 &&
				std::equal(random.begin()+16,random.end(),app.context.begin()));
		}else if(revoke){
			CHECK(app.transfers==revoke);
		}else{
			CHECK(!app.transfers && !app.wire.calls);
		}
		return ok;
	}
};
}
int main(){
	SecretBuffer<SealedBytes+16> input,second;
	CHECK(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()));
	CHECK(std::cin.read(reinterpret_cast<char*>(second.data()),second.size()) && std::cin.peek()==EOF);
	for(unsigned i=2;i<=5;++i){ Test test(input.data()); test.revokeBeforeCommit(i); }
	changeKeys(input.data()); changeInterrupted(input.data());
	Test same(input.data());
	same.replacement();
	Test good(input.data());
	good.registration();
	CHECK(good.run(good.control.registration));
	// 公開IDが同じでも、別の個体根と鍵IDで作った正しい画像を受け入れない。
	Test different(second.data());
	different.registration();
	CHECK(different.run(different.control.registration));
	Test mixed(input.data());
	mixed.control.registration=different.control.registration;
	CHECK(!mixed.run(mixed.control.registration));
	const auto n=good.control.registration.image.bytes.size();
	for(std::size_t i=0;i<n;++i){
		Test test(input.data());
		test.control.registration.image.bytes[i]^=1;
		CHECK(!test.run(test.control.registration));
	}
	for(unsigned i=0;i<12;++i){
		Test test(input.data());
		auto& r=test.control.registration;
		auto original=r;
		switch(i){
		case 0:++r.identity.chip[0]; break;
		case 1:++r.identity.board[0]; break;
		case 2:++r.identity.epoch; break;
		case 3:++r.identity.principal; break;
		case 4:++r.version[2]; break;
		case 5:test.control.enabled=false; break;
		case 6:test.keys.stop(); break;
		case 7:++r.image.bytes.back(); break;
		default:break;
		}
		CHECK(!test.run(i==7?original:r,0,i>=8?i-7:0));
	}
	for(unsigned at=1;at<=17;++at){
		for(unsigned fault:{0,5}){
			Test test(input.data());
			CHECK(!test.run(test.control.registration,at,fault));
		}
	}
	std::cout<<"Protected AESKey: reissue, stale head, reentry, swapped root, "<<n<<" byte changes, 12 identity/RNG failures, 34 communication and 4 commit revocations PASS\n";
}
