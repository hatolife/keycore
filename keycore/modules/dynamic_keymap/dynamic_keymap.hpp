#pragma once
#include <keycore/event.hpp>
namespace keycore {
// 設定通信や永続化とは独立して、呼び出し元が所有するキーマップを変更する。
class DynamicKeymap {
	Action* map_;
	std::size_t keys_, layers_;
public:
	DynamicKeymap(Action* map,std::size_t keys,std::size_t layers):map_(map),keys_(keys),layers_(layers){}
	std::size_t keys() const{ return keys_; }
	std::size_t layers() const{ return layers_; }
	bool valid() const{ return map_ && keys_ && keys_<=65535 && layers_ && layers_<=32; }
	bool validAction(Action a) const{
		if(a.layer>=layers_){ return false; }
		if(a.transparent && (a.usage || a.mods || a.layer || a.dual)){ return false; }
		if(a.usage && (a.usage<4 || a.usage>=0xe0)){ return false; }
		if(a.layer && (a.mods || (a.usage && !a.dual))){ return false; }
		if(a.dual && (!a.usage || (!a.mods && !a.layer))){ return false; }
		return true;
	}
	bool get(std::size_t layer,std::size_t key,Action& a) const{
		if(!valid() || layer>=layers_ || key>=keys_){ return false; }
		a=map_[layer*keys_+key]; return true;
	}
	bool set(std::size_t layer,std::size_t key,Action a){
		if(!valid() || layer>=layers_ || key>=keys_ || !validAction(a)){ return false; }
		map_[layer*keys_+key]=a;
		return true;
	}
};
}
