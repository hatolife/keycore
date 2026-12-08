#pragma once
#include <keycore/event.hpp>
#include <array>
namespace ss44 {
// 1要求の候補だけを保留する。他入力・未成立の解放では要求を失効させて通常入力へ戻す。
// 保留中は呼出し側が論理エンジンの時刻更新を止め、元の時刻で再生する。
class ConditionalPresenceCapture {
	std::array<keycore::Event,4> events_{};
	std::size_t count_=0;
	std::uint32_t mask_=0,held_=0,seen_=0,discard_=0;
	bool active_=false,armed_=false,complete_=false,failed_=false;
	template<class Emit> void replay(Emit emit){ for(std::size_t i=0;i<count_;++i){ emit(events_[i]); } count_=0; held_=seen_=0; }
public:
	void begin(std::uint32_t mask){ mask_=mask; held_=seen_=0; count_=0; active_=mask!=0; armed_=complete_=failed_=false; }
	void phase(bool armed,bool complete){ armed_=armed; complete_=complete; }
	bool failed() const{ return failed_; }
	bool active() const{ return active_; }
	bool pending() const{ return count_!=0; }
	std::uint32_t seen() const{ return seen_; }
	template<class Emit> bool forward(keycore::Event e,bool local,bool idle,Emit emit){
		std::uint32_t bit=0; if(local && e.key<32){ bit=std::uint32_t{1}<<e.key; }
		// 通信断等の取消では保留中の入力を再生せず、実解放まで破棄する。
		if(e.cancel){
			if(active_ && !failed_){ failed_=true; discard_|=held_; count_=0; held_=seen_=0; }
			return true;
		}
		if(bit&discard_){ if(!e.down){ discard_&=~bit; } return false; }
		if(!active_ || failed_){ return true; }
		const bool target=(bit&mask_)!=0;
		if(!target || !armed_ || (!count_ && (!e.down || !idle)) || (e.down && ((seen_&bit) || complete_)) || (!e.down && (!(held_&bit) || !complete_)) || count_==events_.size()){
			failed_=true; replay(emit); return true;
		}
		events_[count_++]=e;
		if(e.down){ held_|=bit; seen_|=bit; }else{ held_&=~bit; }
		return false;
	}
	template<class Emit> void end(bool accepted,bool replaySafe,Emit emit){
		if(!active_){ return; }
		if(!accepted && replaySafe){ replay(emit); }
		else{ discard_|=held_; count_=0; held_=seen_=0; }
		active_=armed_=complete_=false;
	}
};
}
