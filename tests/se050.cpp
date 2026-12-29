#include "../keycore/auth/element/se050.hpp"
#include "../keycore/platform/rp2350/assertion_gateway.hpp"
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <vector>

namespace {
using namespace keycore;
using Byte=std::uint8_t;
using Bytes=std::vector<Byte>;
using R=ElementResult;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
Se050Profile profile(){
	Se050Profile p;
	p.identity.chip[0]=1; p.identity.board[0]=2;
	p.identity.principal=0x4b410001; p.identity.epoch=5;
	p.session[0]=3;
	// 実機の版を仮定せず、応答照合用の合成値を使用する。
	p.version={{3,7,9,0,2,1,4}};
	return p;
}
ElementKey credential(){
	ElementKey key{profile().identity,ElementPurpose::FidoEs256,0x4b430001,8};
	key.rp.fill(0x12); key.credential.fill(0x34);
	return key;
}
using AuthData=std::array<Byte,37>;
AuthData data(Byte flags=1){
	AuthData bytes{}; const auto rp=credential().rp;
	std::copy(rp.begin(),rp.end(),bytes.begin()); bytes[32]=flags; bytes[36]=7; return bytes;
}
ElementHash client(){ ElementHash hash{}; hash.fill(0x56); return hash; }
ElementHash digest(Byte flags=1){
	const auto auth=data(flags); const auto hash=client();
	Bytes message(auth.begin(),auth.end()); message.insert(message.end(),hash.begin(),hash.end());
	ElementHash d; CHECK(SHA256(message.data(),message.size(),d.data())); return d;
}
bool clear(const ElementOutput& out){
	return out.signature.size==0 && out.signature.der==decltype(out.signature.der){} && out.created==ElementHandle{};
}

struct Authority {
	ElementInput sample{0,9,0,true,false};
	bool valid=true, uv=false;
	ElementOperation expected=ElementOperation::Generate;
	ElementHandle registered{};
	ElementInput input() const{ return sample; }
	bool allows(const ElementRequest& r) const{
		if(!valid || r.operation!=expected || !(r.handle.key==credential()) || r.usbGeneration!=9){ return false; }
		if(r.operation==ElementOperation::Generate){ return registered==ElementHandle{} && r.handle.point==ElementPoint{}; }
		if(!(registered==r.handle)){ return false; }
		if(r.operation==ElementOperation::Delete){ return true; }
		return r.userVerified==uv && r.digest==digest(uv?5:1);
	}
};

// 試験鍵を模擬チップ内でのみ所有する。公開点とDER署名をMbed TLSと相互検証する。
class Wire {
	EVP_PKEY* private_=nullptr;
	ElementPoint point_{};
	void generate(){
		CHECK(!private_);
		private_=EVP_PKEY_Q_keygen(nullptr,nullptr,"EC","prime256v1");
		std::size_t size=0;
		CHECK(private_ && EVP_PKEY_get_octet_string_param(private_,OSSL_PKEY_PARAM_PUB_KEY,
			point_.data(),point_.size(),&size)==1 && size==point_.size());
	}
	Bytes signature(const Byte* input){
		CHECK(private_);
		EVP_PKEY_CTX* ctx=EVP_PKEY_CTX_new(private_,nullptr);
		CHECK(ctx && EVP_PKEY_sign_init(ctx)==1 && EVP_PKEY_CTX_set_signature_md(ctx,EVP_sha256())==1);
		Bytes der(72); std::size_t size=der.size();
		CHECK(EVP_PKEY_sign(ctx,der.data(),&size,input,32)==1);
		EVP_PKEY_CTX_free(ctx); der.resize(size); return der;
	}
	static Bytes tlv(const Bytes& value){
		Bytes bytes{0x41,static_cast<Byte>(value.size())};
		bytes.insert(bytes.end(),value.begin(),value.end()); return bytes;
	}
public:
	Wire()=default;
	Wire(const Wire&)=delete;
	Wire& operator=(const Wire&)=delete;
	~Wire(){ EVP_PKEY_free(private_); }
	enum Fault { None, WrongVersion, InvalidMemory, Full, WrongKind, Transient, Swap, InvalidPoint, InvalidSignature,
		Truncated, Overrun, BadTag, BadLength, BadStatus, Disconnect, Lose, Extra, NoDelete, Exists, WrongDigest };
	Fault fault=None;
	bool online=true;
	unsigned calls=0, generateCount=0, signCount=0, deleteCount=0, faultAt=0;
	std::function<void(unsigned)> after;
	bool authenticated(const ElementIdentity& identity,const std::array<Byte,16>& session) const{
		return online && identity==profile().identity && session==profile().session;
	}
	bool exchange(const Byte* tx,std::size_t length,Byte* rx,std::size_t capacity,std::size_t& size){
		++calls;
		const auto mode=(faultAt && calls!=faultAt)?None:fault;
		const Bytes command(tx,tx+length);
		Bytes result;
		if(command==Bytes{0x80,4,0,0x20,0x0b}){
			const auto version=profile().version;
			result=tlv(Bytes(version.begin(),version.end()));
			if(mode==WrongVersion){ result[3]^=1; }
		}else if(command==Bytes{0x80,4,0,0x22,3,0x41,1,1,6}){
			result=tlv(mode==Full?Bytes{0,0}:mode==InvalidMemory?Bytes{0x80,0}:Bytes{0x7f,0xff});
		}else if(command==Bytes{0x80,4,0,0x27,6,0x41,4,0x4b,0x43,0,1,0}){
			result=tlv({static_cast<Byte>((private_ || mode==Exists)?1:2)});
		}else if(command==Bytes{0x80,1,0x61,0,29,0x11,18,8,0x4b,0x41,0,1,0x10,0x26,0,0,
			8,0,0,0,0,0x20,0,0,0,0x41,4,0x4b,0x43,0,1,0x42,1,3}){
			++generateCount; generate();
		}else if(command==Bytes{0x80,2,0,0x26,6,0x41,4,0x4b,0x43,0,1,0}){
			CHECK(private_); result={0x41,1,1,0x42,1,1};
			if(mode==WrongKind){ result[2]=3; }
			if(mode==Transient){ result[5]=2; }
		}else if(command==Bytes{0x80,2,0,0,6,0x41,4,0x4b,0x43,0,1,0}){
			CHECK(private_); result=tlv(Bytes(point_.begin(),point_.end()));
			if(mode==Swap){ result.back()^=1; }
			if(mode==InvalidPoint){ std::fill(result.begin()+3,result.end(),0); }
		}else if(command.size()==49 && Bytes(command.begin(),command.begin()+16)==
				Bytes{0x80,3,0x0c,9,43,0x41,4,0x4b,0x43,0,1,0x42,1,0x21,0x43,32}){
			++signCount; CHECK(command.back()==0);
			const auto expected=digest(), verified=digest(5);
			CHECK(std::equal(expected.begin(),expected.end(),tx+16) || std::equal(verified.begin(),verified.end(),tx+16));
			ElementHash wrong{};
			result=tlv(signature(mode==WrongDigest?wrong.data():tx+16));
			if(mode==InvalidSignature){ result[2]^=1; }
		}else if(command==Bytes{0x80,4,0,0x28,6,0x41,4,0x4b,0x43,0,1}){
			++deleteCount; CHECK(private_);
			if(mode!=NoDelete){ EVP_PKEY_free(private_); private_=nullptr; point_={}; }
		}else{ CHECK(false); }
		if(after){ after(calls); }
		if(mode==Disconnect){ online=false; }
		if(mode==Lose){ return false; }
		if(mode==Overrun){ size=capacity+1; return true; }
		if(mode==BadTag && !result.empty()){ result[0]^=1; }
		if(mode==BadLength && result.size()>1){ ++result[1]; }
		if(mode==Extra){ result.push_back(0); }
		result.push_back(mode==BadStatus?0x69:0x90);
		if(mode!=Truncated){ result.push_back(0); }
		CHECK(result.size()<=capacity);
		std::copy(result.begin(),result.end(),rx); size=result.size(); return true;
	}
};

struct Fixture {
	Wire wire;
	Authority authority;
	Se050P256<Wire> driver{wire,profile()};
	FidoElement<Se050P256<Wire>,Authority> service{driver,authority,{PresenceMode::Key,1,0},1};
	ElementOutput out{};
	void probe(){
		Se050Capacity capacity;
		CHECK(driver.probe(capacity) && capacity.saturated && capacity.bytes==0x7fff);
	}
	R tick(unsigned keys=0,unsigned elapsed=20){
		authority.sample.now+=elapsed; authority.sample.keys=keys;
		out.signature.size=22; out.signature.der.fill(0xaa); out.created.point.fill(0xaa);
		const auto r=service.poll(out);
		if(r==R::Waiting || r==R::Denied || r==R::Fault){ CHECK(clear(out)); }
		return r;
	}
	R approve(){
		for(unsigned k:{0,0,1,1,0}){ CHECK(tick(k)==R::Waiting); }
		return tick();
	}
	void generate(){
		probe(); CHECK(service.beginGenerate(credential(),1000));
		CHECK(approve()==R::Created && out.created.key==credential() && out.created.point[0]==4 && !out.signature.size);
		authority.registered=out.created; CHECK(tick()==R::Denied && wire.generateCount==1);
	}
	void assertion(){
		authority.expected=ElementOperation::Assert;
		CHECK(service.beginAssertion(authority.registered,data(authority.uv?5:1),client(),1000));
	}
	void erase(){
		authority.expected=ElementOperation::Delete;
		CHECK(service.beginDelete(authority.registered,1000));
	}
};

void rejectMalformed(ElementEs256Verifier& verifier,const ElementHash& hash,const ElementSignature& original){
	auto reject=[&](const ElementSignature& sig){ CHECK(!verifier.verify(hash,sig)); };
	for(std::size_t n=0;n<=original.der.size()+1;++n){
		if(n!=original.size){ auto sig=original; sig.size=n; reject(sig); }
	}
	auto sig=original;
	sig.size=SIZE_MAX; reject(sig);
	for(std::size_t i:{std::size_t(2),std::size_t(4+original.der[3])}){
		sig=original; sig.der[i]=0x04; reject(sig);
		sig=original; sig.der[i+1]=0; reject(sig);
		sig=original; sig.der[i+1]=0xff; reject(sig);
		sig=original; sig.der[i+2]|=0x80; reject(sig);
		sig=original; sig.der[i+2]=0; sig.der[i+3]=0; reject(sig);
		if(original.size<original.der.size()){
			sig=original;
			std::copy_backward(sig.der.begin()+i+2,sig.der.begin()+sig.size,sig.der.begin()+sig.size+1);
			sig.der[i+2]=0; ++sig.size; ++sig.der[1]; ++sig.der[i+1]; reject(sig);
		}
	}
}
void lifecycle(){
	Fixture f; f.generate();
	auto handle=f.authority.registered;
	for(bool uv:{false,true}){
		f.authority.uv=uv; f.authority.expected=ElementOperation::Assert;
		auto d=data(uv?5:1); auto hash=client(); auto copy=handle;
		CHECK(f.service.beginAssertion(copy,d,hash,1000));
		d.fill(0); hash.fill(0); copy={};
		CHECK(!f.service.beginDelete(handle,1000));
		CHECK(f.approve()==R::Signed && f.out.created==ElementHandle{});
		ElementEs256Verifier verify;
		CHECK(verify.load(handle.point) && verify.verify(digest(uv?5:1),f.out.signature));
		CHECK(!verify.verify(digest(uv?1:5),f.out.signature));
		rejectMalformed(verify,digest(uv?5:1),f.out.signature);
		CHECK(!verify.load({}) && !verify.verify(digest(uv?5:1),f.out.signature));
		CHECK(f.tick()==R::Denied);
	}
	CHECK(f.wire.signCount==2);
	f.erase(); CHECK(f.approve()==R::Deleted && clear(f.out) && f.wire.deleteCount==1);
	f.authority.registered={}; f.authority.expected=ElementOperation::Assert;
	CHECK(!f.service.beginAssertion(handle,data(5),client(),1000));
}

void authorization(){
	Fixture f; f.generate(); f.authority.expected=ElementOperation::Assert;
	const auto start=f.wire.calls; auto& h=f.authority.registered;
	for(unsigned i=0;i<11;++i){
		auto bad=h;
		switch(i){
		case 0: ++bad.key.identity.chip[17]; break;
		case 1: ++bad.key.identity.board[15]; break;
		case 2: ++bad.key.identity.epoch; break;
		case 3: ++bad.key.identity.principal; break;
		case 4: ++bad.key.object; break;
		case 5: ++bad.key.generation; break;
		case 6: bad.key.purpose=static_cast<ElementPurpose>(2); break;
		case 7: bad.key.rp[31]^=1; break;
		case 8: bad.key.credential[31]^=1; break;
		case 9: bad.point[64]^=1; break;
		case 10: bad.point[0]=2; break;
		}
		CHECK(!f.service.beginAssertion(bad,data(),client(),1000));
	}
	for(unsigned flags:{0,2,4,5,9,0x41,0x81,0xff}){
		CHECK(!f.service.beginAssertion(h,data(flags),client(),1000));
	}
	auto wrong=data(); wrong[0]^=1;
	CHECK(!f.service.beginAssertion(h,wrong,client(),1000));
	CHECK(!f.service.beginAssertion(h,data(),{},1000) && !f.service.beginAssertion(h,data(),client(),0));
	CHECK(!f.service.beginDelete(h,1000) && !f.service.beginGenerate(h.key,1000));
	f.authority.sample.settings=true; CHECK(!f.service.beginAssertion(h,data(),client(),1000));
	f.authority.sample.settings=false;
	f.assertion();
	for(unsigned i=0;i<5;++i){ CHECK(f.tick(1)==R::Waiting); }
	f.service.cancel(); CHECK(f.tick()==R::Denied);
	f.assertion(); CHECK(f.tick(0,101)==R::Denied);
	f.assertion(); CHECK(f.tick(0,1000)==R::Denied);
	f.assertion(); f.authority.sample.settings=true; CHECK(f.tick()==R::Denied);
	f.authority.sample.settings=false; f.assertion(); ++f.authority.sample.usbGeneration;
	CHECK(f.tick()==R::Denied); --f.authority.sample.usbGeneration;
	f.assertion(); f.authority.valid=false; CHECK(f.tick()==R::Denied);
	f.authority.valid=true; f.assertion(); f.authority.sample.trusted=false; CHECK(f.tick()==R::Denied);
	CHECK(f.wire.calls==start && !f.wire.signCount);
}
void boundary(){
	using namespace keycore::rp2350;
	Fixture f; f.generate(); f.authority.expected=ElementOperation::Assert;
	struct Registry {
		ElementHandle handle;
		bool registered=true;
		std::function<void()> onFind;
		bool find(const ElementHash&,ElementHandle& out){
			if(onFind){ onFind(); }
			out=handle; return registered;
		}
	} registry{f.authority.registered,true,{}};
	AssertionGateway<decltype(f.service),Registry> gateway(f.service,registry);
	AssertionPacket packet{{1,1,0}};
	const auto auth=data(); const auto hash=client(); const auto id=registry.handle.key.credential;
	std::copy(id.begin(),id.end(),packet.begin()+3);
	std::copy(auth.begin(),auth.end(),packet.begin()+35);
	std::copy(hash.begin(),hash.end(),packet.begin()+72);
	for(std::size_t i=0;i<packet.size();++i){
		packet[i]^=1; CHECK(!gateway.begin(packet)); packet[i]^=1;
	}
	registry.registered=false; CHECK(!gateway.begin(packet)); registry.registered=true;
	registry.onFind=[&](){ CHECK(!gateway.begin(packet)); gateway.cancel(); };
	CHECK(!gateway.begin(packet)); registry.onFind={};
	AssertionReply reply;
	auto poll=[&](std::uint32_t id,std::uint64_t keys){
		f.authority.sample.now+=20; f.authority.sample.keys=keys;
		reply.fill(0xff); const auto status=gateway.poll(id,reply);
		if(status!=2){ CHECK(reply==AssertionReply{}); }
		return status;
	};
	CHECK(poll(0,0)==0);
	auto ticket=gateway.begin(packet);
	CHECK(ticket && !gateway.begin(packet) && poll(ticket+1,0)==0 && poll(ticket,0)==1);
	gateway.cancel(); CHECK(poll(ticket,0)==0 && f.wire.signCount==0);
	const auto current=gateway.begin(packet);
	CHECK(current>ticket && poll(ticket,0)==0);
	auto original=packet; packet.fill(0);
	for(unsigned keys:{0,0,1,1,0}){ CHECK(poll(current,keys)==1); }
	CHECK(poll(current,0)==2 && f.wire.signCount==1);
	ElementSignature sig{};
	sig.size=reply[0]; std::copy(reply.begin()+1,reply.end(),sig.der.begin());
	ElementEs256Verifier verifier;
	CHECK(verifier.load(registry.handle.point) && verifier.verify(digest(),sig));
	for(std::size_t i=sig.size+1;i<reply.size();++i){ CHECK(!reply[i]); }
	CHECK(poll(current,0)==0);
	ticket=gateway.begin(original); CHECK(ticket>current);
	++f.authority.sample.usbGeneration; CHECK(poll(ticket,0)==0); --f.authority.sample.usbGeneration;
	ticket=gateway.begin(original); CHECK(ticket);
	for(unsigned keys:{0,0,1,1,0}){ CHECK(poll(ticket,keys)==1); }
	f.wire.after=[&](unsigned){ gateway.cancel(); };
	CHECK(poll(ticket,0)==0 && f.wire.signCount==1 && !gateway.begin(original));
}
void probeLimits(){
	for(unsigned i=0;i<10;++i){
		Wire wire; auto p=profile();
		switch(i){
		case 0: p.identity.chip={}; break;
		case 1: p.identity.board={}; break;
		case 2: ++p.identity.epoch; break;
		case 3: p.identity.principal=0x4b410000; break;
		case 4: p.identity.principal=0x4b430001; break;
		case 5: ++p.identity.principal; break;
		case 6: p.session={}; break;
		case 7: p.session[15]^=1; break;
		case 8: p.version[0]=0; break;
		case 9: p.version[4]=0; break;
		}
		Se050P256<Wire> driver{wire,p};
		Se050Capacity out{300,true};
		CHECK(!driver.probe(out) && !out.bytes && !out.saturated && !wire.calls);
	}
	Fixture pending;
	CHECK(pending.service.beginGenerate(credential(),1000));
	CHECK(pending.approve()==R::Fault && !pending.wire.calls);
	Fixture f;
	f.wire.after=[&](unsigned){
		Se050Capacity out{300,true};
		CHECK(!f.driver.probe(out) && !out.bytes && !out.saturated);
	};
	f.generate(); CHECK(f.wire.calls==6);
}
void interrupted(){
	// 各コマンドの実行後に応答不明、失効、不正な状態語または長さ異常を起こす。
	for(auto mode:{Wire::Lose,Wire::Disconnect,Wire::BadStatus,Wire::Truncated,Wire::Overrun}){
		for(unsigned at=1;at<=13;++at){
			Fixture f; f.wire.fault=mode; f.wire.faultAt=at;
			if(at<=2){
				Se050Capacity capacity;
				CHECK(!f.driver.probe(capacity) && !capacity.bytes);
				CHECK(!f.driver.probe(capacity));
			}else{
				if(at<=6){
					f.probe(); CHECK(f.service.beginGenerate(credential(),1000));
				}else{
					f.generate(); f.assertion();
					if(at>9){ CHECK(f.approve()==R::Signed); f.erase(); }
				}
				CHECK(f.approve()==R::Fault && f.tick()==R::Fault);
				CHECK(!f.service.beginGenerate(credential(),1000));
			}
			CHECK(f.wire.calls==at && f.wire.generateCount==(at>=4?1u:0u) &&
				f.wire.signCount==(at>=9?1u:0u) && f.wire.deleteCount==(at>=12?1u:0u));
		}
	}
	for(unsigned at=7;at<=9;++at){
		Fixture f; f.generate(); f.assertion();
		f.wire.after=[&](unsigned call){ if(at==call){ f.service.cancel(); } };
		CHECK(f.approve()==R::Fault && f.tick()==R::Fault && f.wire.signCount==(at==9?1u:0u));
	}
}
void faults(){
	for(auto fault:{Wire::WrongVersion,Wire::InvalidMemory,Wire::Truncated,Wire::Overrun,Wire::BadLength,
		Wire::BadTag,Wire::BadStatus,Wire::Extra,Wire::Disconnect,Wire::Lose}){
		Fixture f; f.wire.fault=fault; Se050Capacity capacity{300,true};
		CHECK(!f.driver.probe(capacity) && !capacity.bytes && !capacity.saturated);
		f.wire.online=true; f.wire.fault=Wire::None;
		CHECK(!f.driver.probe(capacity));
	}
	for(auto fault:{Wire::WrongKind,Wire::Transient,Wire::InvalidPoint,Wire::Exists,Wire::Lose,Wire::Full}){
		Fixture f; f.wire.fault=fault;
		if(fault==Wire::Lose){ f.wire.faultAt=4; }
		Se050Capacity capacity; CHECK(f.driver.probe(capacity));
		CHECK(f.service.beginGenerate(credential(),1000));
		CHECK(f.approve()==R::Fault && f.tick()==R::Fault && !f.service.beginGenerate(credential(),1000));
		CHECK(f.wire.generateCount==((fault==Wire::Exists || fault==Wire::Full)?0u:1u));
	}
	for(auto fault:{Wire::InvalidSignature,Wire::WrongDigest,Wire::BadLength,Wire::BadStatus,Wire::Overrun,
			Wire::Truncated,Wire::Disconnect,Wire::Lose,Wire::Extra,Wire::Swap,Wire::WrongKind}){
		Fixture f; f.generate(); f.assertion();
		f.wire.fault=fault;
		if(fault!=Wire::Swap && fault!=Wire::WrongKind){ f.wire.faultAt=f.wire.calls+3; }
		CHECK(f.approve()==R::Fault && f.tick()==R::Fault);
		CHECK(f.wire.signCount==((fault==Wire::Swap || fault==Wire::WrongKind)?0u:1u));
	}
	for(unsigned step:{1,2,3}){
		Fixture f; f.generate(); f.assertion();
		const auto at=f.wire.calls+step;
		f.wire.after=[&](unsigned n){
			ElementOutput nested{}; CHECK(f.service.poll(nested)==R::Denied && clear(nested));
			if(n==at){ f.authority.valid=false; }
		};
		CHECK(f.approve()==R::Fault && f.wire.signCount==(step==3?1u:0u));
	}
	for(auto fault:{Wire::Swap,Wire::NoDelete,Wire::Lose}){
		Fixture f; f.generate(); f.erase(); f.wire.fault=fault;
		if(fault==Wire::Lose){ f.wire.faultAt=f.wire.calls+3; }
		CHECK(f.approve()==R::Fault && f.tick()==R::Fault);
		CHECK(f.wire.deleteCount==(fault==Wire::Swap?0u:1u));
	}
	Fixture f; f.generate(); f.assertion(); f.wire.online=false;
	CHECK(f.approve()==R::Fault && !f.wire.signCount);
}
}
int main(){
	lifecycle(); authorization(); boundary(); probeLimits(); interrupted(); faults();
	std::cout<<"SE050 APDU, FIDO assertion, OpenSSL/Mbed TLS ES256, authorization and failures PASS\n";
}
