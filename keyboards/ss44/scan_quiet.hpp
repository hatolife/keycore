#pragma once
#include <debounce.hpp>
namespace ss44 {
// 生入力と安定状態の両方が解放されている連続走査区間を管理する。
class ScanQuiet {
	std::uint32_t lastScan_=0, quietSince_=0, quietDelay_=0;
	bool scanned_=false, quiet_=false;
public:
	template<class States> void sample(std::uint32_t now,std::uint32_t delay,const States& states){
		bool released=true;
		for(const auto& state:states){ if(state.candidate || state.stable){ released=false; break; } }
		if(!scanned_ || now-lastScan_>5u || !quiet_ || delay!=quietDelay_){ quietSince_=now; }
		scanned_=true; lastScan_=now; quiet_=released; quietDelay_=delay;
	}
	std::uint32_t sampleTime() const{ return lastScan_; }
	bool fresh(std::uint32_t now) const{ return scanned_ && now-lastScan_<=5u; }
	bool released(std::uint32_t now) const{ return scanned_ && quiet_ && now-lastScan_<=5u && now-quietSince_>=quietDelay_; }
};
}
