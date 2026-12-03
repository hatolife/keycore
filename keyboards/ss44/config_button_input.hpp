#pragma once
#include <debounce.hpp>
namespace ss44 {
// ボタン入力はマトリクスやHIDから独立し、実測時刻と単回取得で拘束する。
class ConfigButtonInput {
	keycore::Debounce state_{};
	std::uint32_t last_=0;
	bool valid_=false,pending_=false;
	const std::uint32_t gap_;
public:
	explicit ConfigButtonInput(std::uint32_t gap):gap_(gap){}
	void reset(){ state_={}; valid_=pending_=false; }
	void sample(bool pressed,std::uint32_t now){
		if(!valid_ || now-last_>gap_){ reset(); }
		state_.update(pressed,now,20); last_=now; valid_=pending_=true;
	}
	bool fresh(std::uint32_t now) const{ return valid_ && now-last_<=gap_; }
	bool pressed(std::uint32_t now) const{ return fresh(now) && state_.candidate && state_.stable; }
	bool released(std::uint32_t now) const{ return fresh(now) && !state_.candidate && !state_.stable; }
	bool raw(std::uint32_t now,std::uint32_t& out) const{ if(!fresh(now)){ return false; } out=state_.candidate; return true; }
	bool take(std::uint32_t now,std::uint32_t& raw,std::uint32_t& stable){
		if(!pending_ || !fresh(now)){ return false; }
		pending_=false; raw=state_.candidate; stable=state_.stable; return true;
	}
};
}
