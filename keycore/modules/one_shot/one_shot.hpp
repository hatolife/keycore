#pragma once
#include <layer.hpp>
namespace keycore {
struct OneShotTrigger { std::size_t key=64; std::uint8_t mods=0,layer=0; std::uint32_t timeout=1000; };
// 予約は物理承認ではない。次の対象キーの解決時だけ消費する。
struct OneShotBinding {
	std::uint8_t mods=0,layer=0;
	Action resolve(LayerMap& map,std::size_t key) const{
		map.hold(layer,true); const auto a=map.resolve(key); map.hold(layer,false); return a;
	}
	// 確定した通常キーの押下と解放に同じ修飾を付ける。Hold等には適用しない。
	Action decorate(Action a) const{ if(a.usage && !a.dual && !a.layer && !a.transparent){ a.mods|=mods; } return a; }
};
class OneShot {
	OneShotBinding pending_{};
	std::uint32_t since_=0,timeout_=0;
public:
	void cancel(){ pending_={}; since_=timeout_=0; }
	void tick(std::uint32_t now){ if(timeout_ && now-since_>=timeout_){ cancel(); } }
	// 複数修飾を合成し、レイヤーは最後に指定されたものを使用する。
	bool arm(std::uint8_t mods,std::uint8_t layer,std::uint32_t now,std::uint32_t timeout){
		if((!mods && !layer) || layer>=32 || !timeout || timeout>60000){ return false; }
		tick(now); pending_.mods|=mods; if(layer){ pending_.layer=layer; } since_=now; timeout_=timeout; return true;
	}
	OneShotBinding peek() const{ return pending_; }
	bool pending() const{ return pending_.mods || pending_.layer; }
	// 呼出し側が対象キーかどうかを決め、取得したBindingを対応する解放まで保持する。
	OneShotBinding take(std::uint32_t now,bool eligible){
		tick(now); if(!eligible){ return {}; } const auto result=pending_; cancel(); return result;
	}
};
}
