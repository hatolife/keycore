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
	Action resolve(std::size_t key) const{
		if(key>=keys_ || !map_){ return {}; }
		for(std::size_t l=layers_;l>0;--l){ if(l==1 || active_[l-1]){ auto a=map_[(l-1)*keys_+key]; if(!a.transparent){ return a; } } }
		return {};
	}
};
inline Action momentary(std::uint8_t layer){ Action a; a.layer=layer; return a; }
}
