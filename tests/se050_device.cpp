#include "se050_applet.hpp"
#include "se050_t1_peer.hpp"
#include "element_steps.hpp"

namespace {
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
	bool run(Se050Registration record,unsigned revoke=0,unsigned fault=0){
		Applet app(source);
		Authority authority;
		Se050T1Element<Peer> access(port);
		Link link(keys,control,record);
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
		auto visit=[&](auto& driver){ return exerciseRegistered(driver,authority,keys,fixture); };
		const bool ok=link.evaluate(access,rng,visit);
		CHECK(!link.evaluate(access,rng,visit));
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
	std::cout<<"Protected AESKey: swapped root, "<<n<<" byte changes, 12 identity/RNG failures, 34 live revocations PASS\n";
}
