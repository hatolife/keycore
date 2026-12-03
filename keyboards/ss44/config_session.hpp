#pragma once
#include <cstdint>
namespace ss44 {
// USB世代の変更はmountedがtrueのままでも保留応答を失効させる。
class ConfigSession {
	std::uint32_t generation_=0;
	bool connected_=false;
public:
	bool matches(std::uint32_t generation,bool available) const{ return available && connected_ && generation==generation_; }
	template<class Reset> bool sync(std::uint32_t generation,bool available,Reset reset){
		if(generation!=generation_ || !available){ generation_=generation; connected_=false; reset(); }
		return connected_;
	}
	// 再接続の確定は通常タスクだけで行う。HIDコールバックからは呼ばない。
	template<class Reset> bool connect(bool available,Reset reset){
		if(!available || connected_){ return false; }
		reset(); connected_=true; return true;
	}
};
}
