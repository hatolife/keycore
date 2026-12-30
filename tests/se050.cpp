#include "se050_fixture.hpp"

namespace {
struct TestAuthority:Authority {
	unsigned fail=0;
	template<class Check,class Sign> bool assertion(const ElementRequest&,Check,Sign sign){
		if(fail==1){ return true; }
		const bool result=sign();
		if(fail==2){ CHECK(result && !sign()); return true; }
		return result && fail!=3;
	}
};
struct Fixture {
	Wire wire;
	TestAuthority authority;
	Se050P256<Wire> driver{wire,profile()};
	FidoElement<Se050P256<Wire>,TestAuthority> service{driver,authority,{PresenceMode::Key,1,0},1};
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
	for(unsigned mode:{1,2,3}){
		Fixture f; f.generate(); f.assertion(); f.authority.fail=mode;
		CHECK(f.approve()==R::Fault && f.service.stopped() && f.tick()==R::Fault);
		CHECK(f.wire.signCount==(mode==1?0u:1u));
	}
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
