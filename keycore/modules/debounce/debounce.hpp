#pragma once
#include <keycore/event.hpp>
namespace keycore {
struct Debounce {
	bool stable=false, candidate=false;
	std::uint32_t changed=0;
	bool update(bool raw, std::uint32_t now, std::uint32_t delay){
		if(raw!=candidate){ candidate=raw; changed=now; }
		if(stable==candidate || now-changed<delay){ return false; }
		stable=candidate;
		return true;
	}
};
}
