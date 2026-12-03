#pragma once
#include <flash_region.hpp>
namespace keycore {
// 予約版リンク時のシンボルのアドレスと、実機から取得したXIP範囲を渡す。
struct Rp2040LayoutEvidence {
	std::size_t capacity;
	std::uintptr_t binaryStart,binaryEnd,reservedStart,reservedEnd,authStart,authEnd,markerStart,markerEnd;
};
// 固定2MiB構成以外では保存を有効にしない。失敗時は出力を無効な配置へ戻す。
inline bool rp2040ReservedLayout(const Rp2040LayoutEvidence& e,std::size_t required,FlashLayout& out){
	out={};
	constexpr std::uintptr_t base=0x10000000u, reserved=0x100fe000u, auth=0x10100000u, end=0x10200000u;
	if(e.capacity!=0x200000u || e.binaryStart!=base || e.binaryEnd<=base || e.binaryEnd>reserved || e.reservedStart!=reserved || e.reservedEnd!=auth || e.authStart!=auth || e.authEnd!=end || e.markerStart!=auth || e.markerEnd!=auth+0x1000u){ return false; }
	const FlashLayout layout{0x200000u,4096,256,{{0xfe000u,0xff000u},{0xff000u,0x100000u}},{0,0xfe000u},{0x100000u,0x200000u},{0x100000u,0x101000u}};
	if(!layout.valid(e.capacity,required)){ return false; }
	out=layout; return true;
}
}
