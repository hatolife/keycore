#pragma once
#include <cstddef>
namespace keycore {
// 生の二値サンプルに対する連続検査。しきい値は乱数源の評価後に決定する。
// 合格はエントロピー量や暗号利用の許可を意味しない。
template<unsigned RepeatLimit,unsigned Window,unsigned MaxIdentical,unsigned StartupWindows> class RawBitHealth {
	static_assert(RepeatLimit>=2 && RepeatLimit<=Window,"invalid repetition limit");
	static_assert(Window>=2 && MaxIdentical>=Window/2+Window%2 && MaxIdentical<Window,"invalid proportion limit");
	static_assert(StartupWindows>0,"startup health check required");
	unsigned run_=0, count_=0, ones_=0, windows_=0;
	bool last_=false, failed_=false;
public:
	void reset(){ run_=count_=ones_=windows_=0; last_=failed_=false; }
	bool failed() const{ return failed_; }
	bool ready() const{ return !failed_ && windows_==StartupWindows; }
	bool observe(bool sample){
		if(failed_){ return false; }
		if(!run_ || sample!=last_){ last_=sample; run_=1; }
		else{ ++run_; }
		if(run_>=RepeatLimit){ failed_=true; return false; }
		++count_;
		if(sample){ ++ones_; }
		if(count_==Window){
			if(ones_>MaxIdentical || count_-ones_>MaxIdentical){ failed_=true; return false; }
			count_=ones_=0;
			if(windows_<StartupWindows){ ++windows_; }
		}
		return true;
	}
};
}
