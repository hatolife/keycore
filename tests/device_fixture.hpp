#pragma once
#include "../keycore/platform/rp2350/device_keys.hpp"
#include <cstdlib>
#include <iostream>
#include <functional>

namespace device_fixture {
using namespace keycore;
using namespace keycore::rp2350;
using Key=SecretBuffer<32>;
using Byte=std::uint8_t;
using Tag=std::array<Byte,32>;
inline DeviceBoot boot(const AnchorId& device){
	DeviceBoot b;
	b.device=device;
	b.isolation=Isolation::Result::Match;
	b.floor={23,72};
	b.running={{{2}},106,23,1};
	b.record.current=b.verified[1]=b.running;
	return b;
}
struct Page {
	Key raw;
	RootPage view{16,0,0x3d3d3d,0xd,0,0,true};
	bool closed=false;
	unsigned calls=0,failAt=0;
	std::function<void(unsigned)> onCall;
	bool valid(){
		++calls;
		if(onCall){ onCall(calls); }
		return calls!=failAt;
	}
	bool inspect(RootPage& out){ out=view; return valid(); }
	bool readPair(unsigned first,Byte* data){
		if(closed || first%2 || first>14 || first!=2*(calls-1)){ std::abort(); }
		std::copy_n(raw.data()+2*first,4,data);
		return valid();
	}
	bool denyUntilReset(){ closed=true; view.software=15; return valid(); }
};
struct Fixture {
	DeviceEnrollment enrollment{};
	Page page;
	AnchorId vault{};
	Key dek,factor;
	std::array<Byte,12> nonce{};
	std::array<Byte,48> wrap{};
	DeviceKeys::TlsImage tls{};
	DeviceKeys::VerifierImage verifier{};
	Tag tag{};
	Key other;
	Tag otherConfirmation{};
	VaultBinding binding() const{ return {vault,7,VaultUnlock::Owner}; }
	VaultDataBinding target() const{ return {vault,190,7}; }
	AnchorScope scope() const{ return {enrollment.device,enrollment.key,13,190,AnchorPurpose::Vault}; }
	template<class Buffer> void read(Buffer& b){
		if(!std::cin.read(reinterpret_cast<char*>(b.data()),b.size())){ std::abort(); }
	}
	Fixture(){
		enrollment.generation=13;
		read(enrollment.device); read(enrollment.key); read(enrollment.confirmation);
		read(page.raw); read(vault); read(dek); read(factor); read(nonce); read(wrap);
		read(tls.record.bytes); read(verifier.record.bytes); read(tag); read(other); read(otherConfirmation);
		if(std::cin.peek()!=EOF){ std::abort(); }
	}
};
}
