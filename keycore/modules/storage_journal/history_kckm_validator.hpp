#pragma once
#include <keymap_image.hpp>
namespace keycore {
// 本形式はKCKM v1の通常キーマップだけを対象とする。実キーマップは変更しない。
class HistoryKckmValidator {
	const DynamicKeymap& map_;
public:
	explicit HistoryKckmValidator(const DynamicKeymap& map):map_(map){}
	bool operator()(std::uint32_t board,const std::uint8_t* in,std::size_t size) const{
		if(!board || !in || !map_.valid() || size!=keymapImageSize(map_)){ return false; }
		if(in[0]!='K' || in[1]!='C' || in[2]!='K' || in[3]!='M' || in[4]!=1 || in[5]!=map_.layers() || read16(in+6)!=map_.keys() || imageRead32(in+8)!=board || imageRead32(in+size-4)!=keymapCrc(in,size-4)){ return false; }
		for(std::size_t i=0;i<map_.layers()*map_.keys();++i){ Action a{}; if(!decodeAction(in+12+4*i,a) || !map_.validAction(a)){ return false; } }
		return true;
	}
};
}
