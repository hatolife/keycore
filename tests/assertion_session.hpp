#pragma once
#include "../keycore/platform/rp2350/assertion_authority.hpp"
#include "../keycore/platform/rp2350/assertion_counter.hpp"

namespace {
using Word=std::uint32_t;
using namespace keycore::rp2350;
using Verification=AssertionVerification;
constexpr PresencePolicy hold{PresenceMode::Hold,1u<<18,1000};
constexpr Word localMask=(1u<<22)-1;
constexpr unsigned samples=56;
// テストでだけ保持する使い捨ての入力。固定長とハッシュはPython側で決める。
struct Requests {
	static constexpr unsigned Size=32*6+118+155;
	const Byte* input;
	ElementHash hash(unsigned i) const{
		ElementHash out;
		std::copy_n(input+32*i,32,out.begin());
		return out;
	}
	ElementKey key() const{
		auto result=credential(); result.rp=hash(0); result.credential=hash(1);
		return result;
	}
	const Byte* packet(bool proof) const{ return input+32*6+(proof?118:0); }
	unsigned length(bool proof) const{ return proof?155:118; }
	AssertionPacket expected(bool proof,Word n) const{
		AssertionPacket out{{1,1,0}};
		std::copy_n(input+32,32,out.begin()+3);
		std::copy_n(input,32,out.begin()+35);
		out[67]=proof?5:1;
		for(unsigned i=0;i<4;++i){ out[68+i]=Byte(n>>(24-8*i)); }
		std::copy_n(input+64,32,out.begin()+72);
		return out;
	}
	void verify(Verification& grant,const AssertionOperation& op) const{
		grant.operation=op;
		grant.rp=hash(0);
		std::copy_n(input+96,32,grant.token.data());
		grant.issued=op.start-10; grant.duration=15000;
		grant.permissions=2; grant.verified=true;
	}
};
struct Sensor {
	AssertionOperation op{};
	ElementInput state{};
	bool available=true,live=true;
	Sensor(const AnchorScope& ledger,Requests request,Word serial,bool proof)
		:Sensor(ledger,request.hash(proof?5:4),serial,proof){}
	Sensor(const AnchorScope& ledger,const ElementHash& digest,Word serial,bool proof){
		op={ledger.device,ledger.key,ledger.generation,9,0x11223344,serial,1000,digest,proof};
		state={op.start,op.usb,0,true,false};
	}
	bool claim(AssertionOperation& out){
		if(!available){ return false; }
		available=false; out=op; return true;
	}
	bool current(const AssertionOperation& check) const{ return !available && live && op==check; }
	ElementInput input() const{ return state; }
	void tick(unsigned i){
		state.now+=20;
		state.keys=i>=3 && i<=54?hold.keys:0;
	}
};
template<class Counter> AnchorScope countScope(AnchorScope src){
	src.object=Counter::Object; src.purpose=AnchorPurpose::Assertion; return src;
}
}
