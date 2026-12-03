#pragma once
#include <rp2040_layout.hpp>
#include <history_migration.hpp>
namespace keycore {
// 24KiB候補のリンカー証拠を検証する。既存8KiB予約版では必ず失敗する。
inline bool rp2040HistoryLayout(const Rp2040LayoutEvidence& e,FlashLayout& legacy,FlashLayout& target){
	legacy={}; target={};
	constexpr std::uintptr_t base=0x10000000u, reserved=0x100fa000u, auth=0x10100000u, end=0x10200000u;
	if(e.capacity!=0x200000u || e.binaryStart!=base || e.binaryEnd<=base || e.binaryEnd>reserved || e.reservedStart!=reserved || e.reservedEnd!=auth || e.authStart!=auth || e.authEnd!=end || e.markerStart!=auth || e.markerEnd!=auth+0x1000u){ return false; }
	const FlashLayout old{0x200000u,4096,256,{{0xfe000u,0xff000u},{0xff000u,0x100000u}},{0,0xfa000u},{0x100000u,0x200000u},{0x100000u,0x101000u}};
	const FlashLayout next{0x200000u,4096,256,{{0xfa000u,0xfc000u},{0xfc000u,0xfe000u}},{0,0xfa000u},{0x100000u,0x200000u},{0x100000u,0x101000u}};
	if(!old.valid(e.capacity,4096) || !next.valid(e.capacity,8192)){ return false; }
	legacy=old; target=next; return true;
}
}
