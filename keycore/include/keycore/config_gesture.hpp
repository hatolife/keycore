#pragma once
#include <cstdint>
namespace keycore {
enum class ConfigGestureKind : std::uint8_t { SingleHold, Chord, ChordHold };
struct ConfigGestureSpec {
	ConfigGestureKind kind=ConfigGestureKind::ChordHold;
	std::uint32_t keys=0, holdMs=3000, chordMs=150;
};
// 左側等の信頼済み生物理入力専用。論理キー・遠隔入力・USB要求は入力源にしない。
class ConfigGesture {
	ConfigGestureSpec spec_;
	const std::uint32_t allowed_,maxGap_;
	enum class State { Release, Armed, Collect, Holding, Fired } state_=State::Release;
	std::uint32_t generation_=0,last_=0,since_=0,seen_=0;
	bool sampled_=false, releasing_=false;
	void resetState(){ state_=State::Release; releasing_=false; seen_=0; }
public:
	ConfigGesture(ConfigGestureSpec spec,std::uint32_t allowed,std::uint32_t maxGap=5):spec_(spec),allowed_(allowed),maxGap_(maxGap){}
	static constexpr bool validSpec(ConfigGestureSpec spec,std::uint32_t allowed){
		if(!spec.keys || (spec.keys & ~allowed)){ return false; }
		const bool multiple=(spec.keys & (spec.keys-1u))!=0;
		switch(spec.kind){
		case ConfigGestureKind::SingleHold: return !multiple && spec.holdMs>=100u && spec.holdMs<=10000u;
		case ConfigGestureKind::Chord: return multiple && spec.holdMs==0 && spec.chordMs>=50u && spec.chordMs<=500u;
		case ConfigGestureKind::ChordHold: return multiple && spec.holdMs>=100u && spec.holdMs<=10000u && spec.chordMs>=50u && spec.chordMs<=500u;
		default: return false;
		}
	}
	bool valid() const{ return maxGap_>=1 && maxGap_<=25 && validSpec(spec_,allowed_); }
	bool configure(ConfigGestureSpec spec){ if(!validSpec(spec,allowed_)){ return false; } spec_=spec; reset(); return true; }
	void reset(){ resetState(); sampled_=false; }
	// 連続走査・安定解放後にだけ新規操作を認識する。操作成立は一度だけ通知する。
	bool sample(std::uint32_t generation,bool eligible,std::uint32_t raw,std::uint32_t stable,std::uint32_t now){
		if(!eligible || !generation || !valid()){ reset(); return false; }
		if(!sampled_ || generation!=generation_ || now-last_>maxGap_){ resetState(); }
		sampled_=true; generation_=generation; last_=now;
		if((raw|stable)&~spec_.keys){ resetState(); return false; }
		switch(state_){
		case State::Fired:
			if(!raw && !stable){ resetState(); releasing_=true; since_=now; }
			return false;
		case State::Release:
			if(raw || stable){ releasing_=false; return false; }
			if(!releasing_){ releasing_=true; since_=now; }
			if(now-since_>=20u){ state_=State::Armed; }
			return false;
		case State::Armed:
			if(!raw){ if(stable){ resetState(); } return false; }
			state_=State::Collect; since_=now; break;
		case State::Collect: break;
		case State::Holding:
			if(raw!=spec_.keys || stable!=spec_.keys){ resetState(); return false; }
			if(now-since_>=spec_.holdMs){ state_=State::Fired; return true; }
			return false;
		}
		if(!raw || (seen_ & ~raw) || (stable & ~raw) || (spec_.kind!=ConfigGestureKind::SingleHold && now-since_>spec_.chordMs)){ resetState(); return false; }
		seen_|=raw;
		if(raw!=spec_.keys || stable!=spec_.keys){ return false; }
		if(spec_.kind==ConfigGestureKind::Chord){ state_=State::Fired; return true; }
		state_=State::Holding; since_=now; return false;
	}
};
}
