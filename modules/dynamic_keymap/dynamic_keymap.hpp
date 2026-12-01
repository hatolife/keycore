#pragma once
#include <keycore/event.hpp>
namespace keycore {
// 設定通信や永続化とは独立して、呼び出し元が所有するキーマップを変更する。
class DynamicKeymap {
	Action* map_;
	std::size_t keys_, layers_;
public:
	DynamicKeymap(Action* map,std::size_t keys,std::size_t layers):map_(map),keys_(keys),layers_(layers){}
	bool set(std::size_t layer,std::size_t key,Action a){
		if(!map_ || layer>=layers_ || key>=keys_ || a.layer>=layers_){ return false; }
		if(a.transparent && (a.usage || a.mods || a.layer || a.dual)){ return false; }
		if(a.dual && (!a.usage || (!a.mods && !a.layer))){ return false; }
		if(a.usage && a.usage<4){ return false; }
		map_[layer*keys_+key]=a;
		return true;
	}
};
}
