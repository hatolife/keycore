#pragma once
#include <tap_dance.hpp>
#include <keymap_image.hpp>
namespace keycore {
struct DanceEntry { std::uint16_t key=0; std::uint8_t layer=0; DanceBinding binding{}; };
constexpr std::size_t DanceRecordSize=32;
// 割当のないキーを保存しない。レイヤー・キー順の重複なしの割当だけを受け付ける。
inline std::size_t danceImageSize(const DynamicKeymap& map,std::size_t count){
	if(!map.valid() || count>map.keys()*map.layers()){ return 0; }
	return 16+DanceRecordSize*count;
}
inline bool danceEntryLess(const DanceEntry& a,const DanceEntry& b){ return a.layer<b.layer || (a.layer==b.layer && a.key<b.key); }
inline bool validDanceEntry(const DynamicKeymap& map,const DanceEntry& e){
	const auto& b=e.binding;
	if(e.key>=map.keys() || e.layer>=map.layers() || !b.valid() || !map.validAction(b.hold)){ return false; }
	for(unsigned i=0;i<b.count;++i){ if(!map.validAction(b.taps[i])){ return false; } }
	for(unsigned i=0;i<b.multiHolds.size();++i){ if((b.multiHoldMask&(1u<<i)) && !map.validAction(b.multiHolds[i])){ return false; } }
	return true;
}
inline void encodeDanceEntry(std::uint8_t* out,const DanceEntry& e){
	const auto& b=e.binding;
	write16(out,e.key); out[2]=e.layer; out[3]=0; out[4]=b.count; out[5]=b.multiHoldMask; write16(out+6,b.term);
	for(unsigned i=0;i<b.taps.size();++i){ Action a{}; if(i<b.count){ a=b.taps[i]; } encodeAction(out+8+4*i,a); }
	encodeAction(out+20,b.hold);
	for(unsigned i=0;i<b.multiHolds.size();++i){ Action a{}; if(b.multiHoldMask&(1u<<i)){ a=b.multiHolds[i]; } encodeAction(out+24+4*i,a); }
}
inline bool emptyDanceAction(Action a){ return !a.usage && !a.mods && !a.layer && !a.dual && !a.transparent; }
inline bool decodeDanceEntry(const DynamicKeymap& map,const std::uint8_t* in,DanceEntry& e){
	DanceEntry d{}; auto& b=d.binding;
	d.key=read16(in); d.layer=in[2]; b.count=in[4]; b.multiHoldMask=in[5]; b.term=read16(in+6);
	if(in[3]){ return false; }
	for(unsigned i=0;i<b.taps.size();++i){ if(!decodeAction(in+8+4*i,b.taps[i]) || (i>=b.count && !emptyDanceAction(b.taps[i]))){ return false; } }
	if(!decodeAction(in+20,b.hold)){ return false; }
	for(unsigned i=0;i<b.multiHolds.size();++i){ if(!decodeAction(in+24+4*i,b.multiHolds[i]) || (!(b.multiHoldMask&(1u<<i)) && !emptyDanceAction(b.multiHolds[i]))){ return false; } }
	if(!validDanceEntry(map,d)){ return false; }
	e=d; return true;
}
// KCTDはキーマップと独立した試験用形式とし、認証情報を格納しない。
inline bool saveDanceImage(const DynamicKeymap& map,std::uint32_t board,const DanceEntry* entries,std::size_t count,std::uint8_t* out,std::size_t size){
	if(!out || !board || (count && !entries) || !size || size!=danceImageSize(map,count)){ return false; }
	for(std::size_t i=0;i<count;++i){ if(!validDanceEntry(map,entries[i]) || (i && !danceEntryLess(entries[i-1],entries[i]))){ return false; } }
	out[0]='K'; out[1]='C'; out[2]='T'; out[3]='D'; out[4]=1; out[5]=static_cast<std::uint8_t>(map.layers()); write16(out+6,static_cast<std::uint16_t>(map.keys())); imageWrite32(out+8,board);
	for(std::size_t i=0;i<count;++i){ encodeDanceEntry(out+12+DanceRecordSize*i,entries[i]); }
	imageWrite32(out+size-4,keymapCrc(out,size-4)); return true;
}
// 出力配列を必要とせず全レコードを検証する。成功時にだけ件数を返す。
inline bool validateDanceImage(const DynamicKeymap& map,std::uint32_t board,const std::uint8_t* in,std::size_t size,std::size_t capacity,std::size_t& count){
	if(!in || !board || size<16 || (size-16)%DanceRecordSize){ return false; }
	const auto n=(size-16)/DanceRecordSize;
	if(size!=danceImageSize(map,n) || n>capacity){ return false; }
	if(in[0]!='K' || in[1]!='C' || in[2]!='T' || in[3]!='D' || in[4]!=1 || in[5]!=map.layers() || read16(in+6)!=map.keys() || imageRead32(in+8)!=board){ return false; }
	if(imageRead32(in+size-4)!=keymapCrc(in,size-4)){ return false; }
	DanceEntry prev{};
	for(std::size_t i=0;i<n;++i){ DanceEntry e{}; if(!decodeDanceEntry(map,in+12+DanceRecordSize*i,e) || (i && !danceEntryLess(prev,e))){ return false; } prev=e; }
	count=n; return true;
}
// 全レコード検証後にだけ出力を更新する。適用許可・入力停止・永続化は呼び出し側の責務とする。
inline bool loadDanceImage(const DynamicKeymap& map,std::uint32_t board,const std::uint8_t* in,std::size_t size,DanceEntry* entries,std::size_t capacity,std::size_t& count){
	std::size_t n=0;
	if(!validateDanceImage(map,board,in,size,capacity,n) || (n && !entries)){ return false; }
	for(std::size_t i=0;i<n;++i){ decodeDanceEntry(map,in+12+DanceRecordSize*i,entries[i]); }
	count=n; return true;
}
}
