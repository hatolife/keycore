#pragma once
#include <rp2040_layout.hpp>
#include <history_migration.hpp>
namespace keycore {
namespace history_layout_detail {
// 24KiB比較版と48KiB製品候補の共通境界を検証する。旧8KiBと認証領域は維持する。
inline bool layout(const Rp2040LayoutEvidence& e,FlashLayout& legacy,FlashLayout& target,std::size_t start,std::size_t bank){
	legacy={}; target={};
	constexpr std::uintptr_t base=0x10000000u, auth=0x10100000u, end=0x10200000u;
	if(e.capacity!=0x200000u || e.binaryStart!=base || e.binaryEnd<=base || e.binaryEnd>base+start || e.reservedStart!=base+start || e.reservedEnd!=auth || e.authStart!=auth || e.authEnd!=end || e.markerStart!=auth || e.markerEnd!=auth+0x1000u){ return false; }
	const FlashLayout old{0x200000u,4096,256,{{0xfe000u,0xff000u},{0xff000u,0x100000u}},{0,start},{0x100000u,0x200000u},{0x100000u,0x101000u}};
	const FlashLayout next{0x200000u,4096,256,{{start,start+bank},{start+bank,0xfe000u}},{0,start},{0x100000u,0x200000u},{0x100000u,0x101000u}};
	if(!old.valid(e.capacity,4096) || !next.valid(e.capacity,bank)){ return false; }
	legacy=old; target=next; return true;
}
}
// 24KiB比較候補専用。48KiB版と既存8KiB版では失敗する。
inline bool rp2040HistoryLayout(const Rp2040LayoutEvidence& e,FlashLayout& legacy,FlashLayout& target){ return history_layout_detail::layout(e,legacy,target,0xfa000u,8192); }
// 0084で採用した48KiB版専用。24KiB版と既存8KiB版では失敗する。
inline bool rp2040History48Layout(const Rp2040LayoutEvidence& e,FlashLayout& legacy,FlashLayout& target){ return history_layout_detail::layout(e,legacy,target,0xf4000u,20480); }
}
