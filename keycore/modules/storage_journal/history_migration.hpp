#pragma once
#include "history_capacity.hpp"
#include "flash_region.hpp"
namespace keycore {
enum class HistoryMigrationStatus { Invalid, CapacityExceeded, Overlap, Ready };
struct HistoryMigrationPlan {
	HistoryMigrationStatus status=HistoryMigrationStatus::Invalid;
	HistoryCapacityEstimate estimate{};
	std::size_t legacyBytes=0, targetBytes=0, simultaneousBytes=0;
};
// 旧スロットを保持したまま新形式を確定できる配置だけを受理する。Flash操作は行わない。
inline HistoryMigrationPlan planHistoryMigration(const FlashLayout& legacy,const FlashLayout& target,std::size_t actualCapacity,std::size_t legacyRequired,HistoryCapacityGeometry geometry,std::uint32_t history,std::uint32_t profiles){
	HistoryMigrationPlan r;
	if(!legacy.valid(actualCapacity,legacyRequired) || target.capacity!=actualCapacity || target.page!=legacy.page || target.sector!=legacy.sector || geometry.pageBytes!=target.page || geometry.sectorBytes!=target.sector){ return r; }
	if(target.firmware.begin!=legacy.firmware.begin || target.firmware.end>legacy.firmware.end || target.auth.begin!=legacy.auth.begin || target.auth.end!=legacy.auth.end || target.marker.begin!=legacy.marker.begin || target.marker.end!=legacy.marker.end){ return r; }
	// 予約領域は実際に割り当てられた同じ大きさの独立バンクから算出する。
	for(auto slot:target.slots){ if(!slot.valid(actualCapacity)){ return r; } }
	const auto first=target.slots[0].end-target.slots[0].begin, second=target.slots[1].end-target.slots[1].begin;
	if(!first || first!=second || first>std::numeric_limits<std::uint32_t>::max()/2 || geometry.reservedBytes!=first*2 || !target.valid(actualCapacity,target.page)){ return r; }
	for(auto old:legacy.slots){ for(auto next:target.slots){ if(old.overlaps(next)){ r.status=HistoryMigrationStatus::Overlap; return r; } } }
	// 旧配置と新配置が互いに重ならないため、合計は実容量以下になる。
	r.legacyBytes=legacy.slots[0].end-legacy.slots[0].begin+legacy.slots[1].end-legacy.slots[1].begin;
	r.targetBytes=first*2;
	r.simultaneousBytes=r.legacyBytes+r.targetBytes;
	r.estimate=estimateHistoryCapacity(geometry,history,profiles);
	if(r.estimate.status==HistoryCapacityStatus::Invalid){ return r; }
	if(r.estimate.status!=HistoryCapacityStatus::Fits){ r.status=HistoryMigrationStatus::CapacityExceeded; return r; }
	if(!target.valid(actualCapacity,r.estimate.bankBytes)){ return r; }
	r.status=HistoryMigrationStatus::Ready;
	return r;
}
}
