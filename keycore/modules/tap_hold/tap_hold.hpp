#pragma once
#include <keycore/event.hpp>
namespace keycore {
struct TapState { Action action{}; std::uint32_t since=0; bool down=false, held=false; };
// 短押しと長押しを判定し、他キー押下で保留中の長押しを確定する。
template<class Resolve,class Emit> class TapHold {
	TapState* states_;
	std::size_t count_;
	std::uint32_t term_;
	std::uint32_t configuredTerm_=0;
	Resolve resolve_;
	Emit emit_;
	void hold(std::size_t i){ auto& s=states_[i]; s.held=true; auto a=s.action; if(a.dual){ a.usage=0; } emitLogicalSlot(emit_,i,a,true); }
public:
	TapHold(TapState* states,std::size_t count,std::uint32_t term,Resolve resolve,Emit emit):states_(states),count_(count),term_(term),resolve_(resolve),emit_(emit){}
	void tick(std::uint32_t now){ for(std::size_t i=0;i<count_;++i){ auto& s=states_[i]; if(s.down && !s.held && now-s.since>=effectiveTerm()){ hold(i); } } }
	// 0はボード既定値を使用し、保留入力がない時だけ設定を変更する。
	bool configureTerm(std::uint32_t term){ if(term>10000 || !idle()){ return false; } configuredTerm_=term; return true; }
	std::uint32_t configuredTerm() const{ return configuredTerm_; }
	std::uint32_t effectiveTerm() const{ if(configuredTerm_){ return configuredTerm_; } return term_; }
	// 新規の物理押下によって保留中のHoldを確定する。
	void interrupt(){ for(std::size_t i=0;i<count_;++i){ auto& p=states_[i]; if(p.down && !p.held){ hold(i); } } }
	bool idle() const{ for(std::size_t i=0;i<count_;++i){ if(states_[i].down || states_[i].held){ return false; } } return true; }
	void cancelRange(std::size_t first,std::size_t count,std::uint32_t now){ cancelInputRange(count_,first,count,now,[this](Event e){ event(e); }); }
	void cancelAll(std::uint32_t now){ cancelRange(0,count_,now); }
	void event(Event e){
		if(e.key>=count_){ return; }
		if(e.cancel){ e.down=false; }else{ tick(e.ms); }
		auto& s=states_[e.key];
		if(s.down==e.down){ return; }
		if(e.down){
			interrupt();
			s=TapState{}; s.down=true; s.since=e.ms; s.action=resolve_(e.key);
			if(!s.action.dual){ hold(e.key); }
		}else{
			if(s.held){ auto a=s.action; if(a.dual){ a.usage=0; } emitLogicalSlot(emit_,e.key,a,false); }
			else if(!e.cancel){ auto a=key(s.action.usage); emitLogicalSlot(emit_,e.key,a,true); emitLogicalSlot(emit_,e.key,a,false); }
			s=TapState{};
		}
	}
};
}
