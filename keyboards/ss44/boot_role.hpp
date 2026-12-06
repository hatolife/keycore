#pragma once
#include <cstdint>
namespace ss44 {
// ホストのバスリセットに続く複数のSOF変化を確認する。給電だけではMasterにならない。
class BootRoleEvidence {
	bool reset_=false,frameKnown_=false;
	std::uint16_t frame_=0;
	unsigned changes_=0;
public:
	bool sample(bool busReset,std::uint16_t frame){
		if(busReset){ reset_=true; frameKnown_=false; changes_=0; }
		if(!reset_){ return false; }
		if(!frameKnown_){ frame_=frame; frameKnown_=true; return false; }
		if(frame!=frame_){ frame_=frame; if(changes_<2){ ++changes_; } }
		return changes_>=2;
	}
};
}
