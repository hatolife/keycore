#pragma once
#include <keycore/event.hpp>
#include <array>
namespace keycore {
class LayerMap {
	const Action* map_;
	std::size_t keys_, layers_;
	std::array<unsigned,32> active_{};
public:
	LayerMap(const Action* map,std::size_t keys,std::size_t layers):map_(map),keys_(keys),layers_(layers>32?32:layers){}
	void hold(unsigned layer,bool down){ if(!layer || layer>=layers_){ return; } auto& n=active_[layer]; if(down){ ++n; }else if(n){ --n; } }
	// 通常割当と追加モジュールの割当を同じレイヤー優先順で解決する。
	template<class Override> std::size_t resolveLayer(std::size_t key,Override hasOverride) const{
		if(key>=keys_ || !map_){ return layers_; }
		for(std::size_t l=layers_;l>0;--l){ if(l==1 || active_[l-1]){ if(hasOverride(l-1,key) || !map_[(l-1)*keys_+key].transparent){ return l-1; } } }
		return layers_;
	}
	unsigned activeLayer() const{ for(std::size_t l=layers_;l>1;--l){ if(active_[l-1]){ return static_cast<unsigned>(l-1); } } return 0; }
	Action resolve(std::size_t key) const{
		if(key>=keys_ || !map_){ return {}; }
		for(std::size_t l=layers_;l>0;--l){ if(l==1 || active_[l-1]){ auto a=map_[(l-1)*keys_+key]; if(!a.transparent){ return a; } } }
		return {};
	}
};
inline Action momentary(std::uint8_t layer){ Action a; a.layer=layer; return a; }
}
