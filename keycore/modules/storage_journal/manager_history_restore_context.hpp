#pragma once
#include <cstdint>
namespace keycore {
// 信頼済み通信層と所有者セッションから構築する復元対象。単一TCP接続番号には拘束しない。
struct ManagerHistoryRestoreContext {
	std::uint64_t device=0,channel=0;
	std::uint32_t generation=0,session=0,revision=0,destination=0;
	bool whole=false;
	bool valid() const{ return device && channel && generation && session && revision && (!whole || !destination); }
	bool operator==(const ManagerHistoryRestoreContext& o) const{ return device==o.device && channel==o.channel && generation==o.generation && session==o.session && revision==o.revision && destination==o.destination && whole==o.whole; }
};
}
