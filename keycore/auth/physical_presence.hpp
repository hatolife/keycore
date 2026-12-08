#pragma once
#include <cstdint>
namespace keycore {
enum class PresenceMode : std::uint8_t { Any, Key, Hold, Chord, Bootsel, Dedicated };
enum class PresenceEvent : std::uint8_t { Idle, Waiting, Accepted, Cancelled, TimedOut, Failed };
struct PresencePolicy {
	PresenceMode mode=PresenceMode::Bootsel;
	std::uint64_t keys=0;
	std::uint32_t holdMs=0;
};
// 物理キーのビット集合は信頼済みのローカル走査からだけ取得する。
class PhysicalPresence {
	static constexpr std::uint32_t stableMs=20, maxGapMs=100;
	PresenceEvent event_=PresenceEvent::Idle;
	PresencePolicy policy_{};
	std::uint64_t mask_=0, candidate_=0, held_=0;
	std::uint32_t start_=0, last_=0, changed_=0, pressed_=0, timeout_=0, generation_=0;
	bool sampled_=false, consumed_=false;
	enum class Phase { Release, Press, Holding, Finish } phase_=Phase::Release;
public:
	static constexpr bool valid(const PresencePolicy& p,std::uint64_t localKeys){
		if(p.keys & ~localKeys){ return false; }
		const bool single=p.keys && !(p.keys & (p.keys-1));
		switch(p.mode){
		case PresenceMode::Any: return localKeys && !p.keys && !p.holdMs;
		case PresenceMode::Key: return single && !p.holdMs;
		case PresenceMode::Hold: return single && p.holdMs>=stableMs && p.holdMs<=10000;
		case PresenceMode::Chord: return p.keys && !single && !p.holdMs;
		case PresenceMode::Bootsel: case PresenceMode::Dedicated: return !p.keys && !p.holdMs;
		default: return false;
		}
	}
	bool begin(PresencePolicy p,std::uint64_t localKeys,bool bootselAvailable,bool dedicatedAvailable,std::uint32_t now,std::uint32_t timeout,std::uint32_t generation,bool settingActive){
		if(event_==PresenceEvent::Waiting || (event_==PresenceEvent::Accepted && !consumed_)){ return false; }
		*this=PhysicalPresence{};
		if(settingActive || !valid(p,localKeys) || !timeout || timeout>=0x80000000u || (p.mode==PresenceMode::Bootsel && !bootselAvailable) || (p.mode==PresenceMode::Dedicated && !dedicatedAvailable)){ event_=PresenceEvent::Failed; return false; }
		policy_=p; mask_=p.keys;
		if(p.mode==PresenceMode::Any){ mask_=localKeys; }
		if(p.mode==PresenceMode::Bootsel || p.mode==PresenceMode::Dedicated){ mask_=1; }
		start_=last_=now; timeout_=timeout; generation_=generation; event_=PresenceEvent::Waiting; return true;
	}
	PresenceEvent event() const { return event_; }
	bool gestureArmed() const{ return event_==PresenceEvent::Waiting && phase_!=Phase::Release; }
	bool gestureComplete() const{ return event_==PresenceEvent::Waiting && phase_==Phase::Finish; }
	void cancel(){ if(event_==PresenceEvent::Waiting || (event_==PresenceEvent::Accepted && !consumed_)){ event_=PresenceEvent::Cancelled; } }
	// 設定操作との競合、接続世代変更、走査途絶は承認を失効させる。
	void sample(std::uint64_t localPressed,bool bootsel,bool dedicated,std::uint32_t now,std::uint32_t generation,bool trusted,bool settingActive){
		if(event_!=PresenceEvent::Waiting && (event_!=PresenceEvent::Accepted || consumed_)){ return; }
		if(!trusted || settingActive || generation!=generation_){ cancel(); return; }
		if(now-start_>=timeout_){ event_=PresenceEvent::TimedOut; return; }
		if(now-last_>maxGapMs){ event_=PresenceEvent::Failed; return; }
		// 未消費の承認は失効だけを検査し、走査によって有効期間を延長しない。
		if(event_==PresenceEvent::Accepted){ return; }
		last_=now;
		std::uint64_t value=localPressed & mask_;
		if(policy_.mode==PresenceMode::Bootsel){ value=bootsel; }
		if(policy_.mode==PresenceMode::Dedicated){ value=dedicated; }
		if(!sampled_ || value!=candidate_){ sampled_=true; candidate_=value; changed_=now; }
		if(phase_==Phase::Holding && value!=held_){ phase_=Phase::Release; }
		if(now-changed_<stableMs){ return; }
		switch(phase_){
		case Phase::Release: if(!value){ phase_=Phase::Press; } break;
		case Phase::Press:
			if(!value || (policy_.mode==PresenceMode::Chord && value!=mask_)){ break; }
			held_=value; pressed_=now;
			if(policy_.mode==PresenceMode::Hold){ phase_=Phase::Holding; }else{ phase_=Phase::Finish; }
			break;
		case Phase::Holding: if(now-pressed_>=policy_.holdMs){ phase_=Phase::Finish; } break;
		case Phase::Finish: if(!value){ event_=PresenceEvent::Accepted; } break;
		}
	}
	// 承認は要求単位で一度だけ消費し、消費直前にも接続と排他を確認する。
	bool take(std::uint32_t now,std::uint32_t generation,bool settingActive){
		if(event_!=PresenceEvent::Accepted || consumed_){ return false; }
		if(generation!=generation_ || settingActive){ cancel(); return false; }
		if(now-start_>=timeout_ || now-last_>maxGapMs){ event_=PresenceEvent::TimedOut; return false; }
		consumed_=true; return true;
	}
};
}
