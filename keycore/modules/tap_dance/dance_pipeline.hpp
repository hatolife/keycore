#pragma once
#include <tap_dance.hpp>
#include <tap_hold.hpp>
namespace keycore {
// Tap Danceを選択したボードだけが利用する入力処理。状態の所有権は呼び出し側にある。
template<class Resolve,class ResolveDance,class Emit> class DancePipeline {
	TapState* normal_;
	DanceState* dancing_;
	std::size_t count_;
	TapHold<Resolve,Emit> hold_;
	TapDance<ResolveDance,Emit> dance_;
public:
	DancePipeline(TapState* normal,DanceState* dancing,std::size_t count,std::uint32_t holdTerm,std::uint32_t danceTerm,Resolve resolve,ResolveDance resolveDance,Emit emit):normal_(normal),dancing_(dancing),count_(count),hold_(normal,count,holdTerm,resolve,emit),dance_(dancing,count,danceTerm,resolveDance,emit){}
	DancePipeline(const DancePipeline&)=delete;
	DancePipeline& operator=(const DancePipeline&)=delete;
	// 通常Tap/Hold時間だけを変更し、Tap Danceの個別時間は保持する。
	bool configureTerm(std::uint32_t term){ return idle() && hold_.configureTerm(term); }
	std::uint32_t configuredTerm() const{ return hold_.configuredTerm(); }
	// 通常Tap/Holdの割込み方針だけを選択し、Tap Danceの挙動は変更しない。
	bool configureInterruptPolicy(TapHoldInterruptPolicy policy){ return idle() && hold_.configureInterruptPolicy(policy); }
	TapHoldInterruptPolicy interruptPolicy() const{ return hold_.interruptPolicy(); }
	// 前段の物理押下で、既に下流へ渡した通常Tap/Holdを確定する。
	void interrupt(){ hold_.interrupt(); }
	void tick(std::uint32_t now){ hold_.tick(now); dance_.tick(now); }
	bool idle() const{ for(std::size_t i=0;i<count_;++i){ if(normal_[i].down || dancing_[i].active){ return false; } } return true; }
	void event(Event e){
		if(e.key>=count_){ return; }
		if(e.cancel){ e.down=false; hold_.event(e); dance_.event(e); return; }
		tick(e.ms);
		if(e.down){
			if(normal_[e.key].down || dancing_[e.key].down){ return; }
			// 保留中の通常Tap/Holdを先に確定してからDanceの割当を解決する。
			hold_.interrupt();
			if(!dance_.event(e)){ hold_.event(e); }
		}else if(normal_[e.key].down){ hold_.event(e); }
		else if(dancing_[e.key].down){ dance_.event(e); }
	}
	// 通信断では既に離されたキーの保留中Danceも破棄する。
	void cancelRange(std::size_t first,std::size_t count,std::uint32_t now){
		cancelInputRange(count_,first,count,now,[this](Event e){ event(e); });
	}
	void cancelAll(std::uint32_t now){ cancelRange(0,count_,now); }
};
}
