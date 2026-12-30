#pragma once
#include "../keycore/platform/rp2350/se050_device.hpp"
#include "se050_requests.hpp"

namespace {
using namespace keycore::rp2350;
struct Control {
	Se050Registration registration{};
	bool enabled=true;
	bool current(const Se050Registration& proposed) const{
		return enabled && proposed==registration;
	}
};
using Link=DeviceKeys::ElementLink<Control>;
struct Root {
	const Byte* raw;
	bool denied=false;
	bool inspect(RootPage& out){ out={16,0,0x3d3d3d,denied?15u:13u,0,0,true}; return true; }
	bool readPair(unsigned row,Byte* out){
		if(denied || row%2 || row>14){ return false; }
		std::copy_n(raw+row*2,4,out);
		return true;
	}
	bool denyUntilReset(){ denied=true; return true; }
};
constexpr std::size_t SealedBytes=32+16+32+102;
bool startDevice(const Byte* input,DeviceKeys& keys,Control& control){
	DeviceBoot boot;
	boot.isolation=Isolation::Result::Match;
	boot.floor={23,72};
	boot.running={{{2}},106,23,1};
	boot.record.current=boot.verified[1]=boot.running;
	DeviceEnrollment e;
	e.device=profile().identity.board; e.generation=13;
	std::copy_n(input+32,16,e.key.begin());
	std::copy_n(input+48,32,e.confirmation.begin());
	control.registration.identity=profile().identity;
	control.registration.version=profile().version;
	std::copy_n(input+80,102,control.registration.image.bytes.begin());
	boot.device=e.device;
	Root source{input};
	return keys.start(boot,e,source) && source.denied;
}
}
