#pragma once
#include <keycore/event.hpp>
#include <array>
namespace keycore {
struct DanceBinding {
	std::array<Action,3> taps{};
	Action hold{};
	std::uint8_t count=0;
	std::array<Action,2> multiHolds{};
	std::uint8_t multiHoldMask=0;
	std::uint16_t term=0;
	bool valid() const{
		if(!count || count>taps.size() || hold.dual || hold.transparent || (multiHoldMask>> (count-1))){ return false; }
		for(unsigned i=0;i<count;++i){ if(taps[i].dual || taps[i].transparent){ return false; } }
		for(unsigned i=0;i<multiHolds.size();++i){ if((multiHoldMask&(1u<<i)) && (multiHolds[i].dual || multiHolds[i].transparent)){ return false; } }
		return true;
	}
};
struct DanceState { DanceBinding binding{}; std::uint32_t since=0; std::uint8_t taps=0; bool active=false,down=false,held=false; Action heldAction{}; };
// 通常キー処理の前段で物理イベントを消費する。出力は通常のアクションだけに限定する。
template<class Resolve,class Emit> class TapDance {
	DanceState* states_;
	std::size_t count_;
	std::uint32_t term_;
	Resolve resolve_;
	Emit emit_;
	void emitTaps(std::size_t i){ auto& s=states_[i]; if(s.taps){ const auto a=s.binding.taps[s.taps-1]; emitLogicalSlot(emit_,i,a,true); emitLogicalSlot(emit_,i,a,false); s.taps=0; } }
	void finish(std::size_t i){ emitTaps(i); states_[i]=DanceState{}; }
	void hold(std::size_t i){
		auto& s=states_[i];
		if(s.taps && (s.binding.multiHoldMask&(1u<<(s.taps-1)))){ s.heldAction=s.binding.multiHolds[s.taps-1]; s.taps=0; }
		else{ emitTaps(i); s.heldAction=s.binding.hold; }
		s.held=true; emitLogicalSlot(emit_,i,s.heldAction,true);
	}
	std::uint32_t term(const DanceState& s) const{ if(s.binding.term){ return s.binding.term; } return term_; }
public:
	TapDance(DanceState* states,std::size_t count,std::uint32_t term,Resolve resolve,Emit emit):states_(states),count_(count),term_(term),resolve_(resolve),emit_(emit){}
	void tick(std::uint32_t now){
		for(std::size_t i=0;i<count_;++i){ auto& s=states_[i]; if(!s.active || s.held || now-s.since<term(s)){ continue; } if(s.down){ hold(i); }else{ finish(i); } }
	}
	bool event(Event e){
		if(e.key>=count_){ return false; }
		auto& s=states_[e.key];
		if(e.cancel){ if(!s.active){ return false; } if(s.held){ emitLogicalSlot(emit_,e.key,s.heldAction,false); } s=DanceState{}; return true; }
		tick(e.ms);
		if(e.down){
			if(s.active && s.down){ return true; }
			for(std::size_t i=0;i<count_;++i){ if(i==e.key){ continue; } auto& other=states_[i]; if(!other.active || other.held){ continue; } if(other.down){ hold(i); }else{ finish(i); } }
			if(!s.active){ auto binding=resolve_(e.key); if(!binding.valid()){ return false; } s=DanceState{}; s.active=true; s.binding=binding; }
			s.down=true; s.since=e.ms; return true;
		}
		if(!s.active){ return false; }
		if(!s.down){ return true; }
		if(s.held){ emitLogicalSlot(emit_,e.key,s.heldAction,false); s=DanceState{}; return true; }
		s.down=false; s.since=e.ms; ++s.taps; if(s.taps==s.binding.count){ finish(e.key); } return true;
	}
};
}
