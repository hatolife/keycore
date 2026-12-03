#pragma once
#include <configuration.hpp>
namespace keycore {
inline std::uint32_t keymapCrc(const std::uint8_t* p,std::size_t size){
	std::uint32_t crc=0xffffffffu;
	for(std::size_t i=0;i<size;++i){ crc^=p[i]; for(unsigned b=0;b<8;++b){ if(crc&1u){ crc=(crc>>1)^0xedb88320u; }else{ crc>>=1; } } }
	return ~crc;
}
inline void imageWrite32(std::uint8_t* p,std::uint32_t v){ for(unsigned i=0;i<4;++i){ p[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
inline std::uint32_t imageRead32(const std::uint8_t* p){ std::uint32_t v=0; for(unsigned i=0;i<4;++i){ v|=static_cast<std::uint32_t>(p[i])<<(8*i); } return v; }
inline std::size_t keymapImageSize(const DynamicKeymap& map){ if(!map.valid()){ return 0; } return 16+4*map.keys()*map.layers(); }
// 固定長ヘッダーとCRCを持つ、認証領域を含まないキーマップ専用イメージを生成する。
inline bool saveKeymap(const DynamicKeymap& map,std::uint32_t board,std::uint8_t* out,std::size_t size){
	if(!out || !map.valid() || size!=keymapImageSize(map)){ return false; }
	for(std::size_t l=0;l<map.layers();++l){ for(std::size_t k=0;k<map.keys();++k){ Action a{}; if(!map.get(l,k,a) || !map.validAction(a)){ return false; } } }
	out[0]='K'; out[1]='C'; out[2]='K'; out[3]='M'; out[4]=1; out[5]=static_cast<std::uint8_t>(map.layers()); write16(out+6,static_cast<std::uint16_t>(map.keys())); imageWrite32(out+8,board);
	for(std::size_t l=0;l<map.layers();++l){ for(std::size_t k=0;k<map.keys();++k){ Action a{}; map.get(l,k,a); encodeAction(out+12+4*(l*map.keys()+k),a); } }
	imageWrite32(out+size-4,keymapCrc(out,size-4)); return true;
}
// 全アクションを変更前に検証する。
inline bool validateKeymapImage(const DynamicKeymap& map,std::uint32_t board,const std::uint8_t* in,std::size_t size){
	if(!in || !map.valid() || size!=keymapImageSize(map)){ return false; }
	if(in[0]!='K' || in[1]!='C' || in[2]!='K' || in[3]!='M' || in[4]!=1 || in[5]!=map.layers() || read16(in+6)!=map.keys() || imageRead32(in+8)!=board){ return false; }
	if(imageRead32(in+size-4)!=keymapCrc(in,size-4)){ return false; }
	for(std::size_t i=0;i<map.layers()*map.keys();++i){ Action a{}; if(!decodeAction(in+12+4*i,a) || !map.validAction(a)){ return false; } }
	return true;
}
// 破損時に一部だけ適用しない。
inline bool loadKeymap(DynamicKeymap& map,std::uint32_t board,const std::uint8_t* in,std::size_t size){
	if(!validateKeymapImage(map,board,in,size)){ return false; }
	for(std::size_t l=0;l<map.layers();++l){ for(std::size_t k=0;k<map.keys();++k){ Action a{}; decodeAction(in+12+4*(l*map.keys()+k),a); map.set(l,k,a); } }
	return true;
}
}
