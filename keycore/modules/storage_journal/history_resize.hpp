#pragma once
#include "history_capacity.hpp"
#include <cstddef>
namespace keycore {
struct HistoryLimits { std::uint32_t history=3, profiles=3; };
enum class HistoryEntryKind { History, Profile };
struct HistoryResizeEntry {
	std::uint32_t id;
	HistoryEntryKind kind;
	bool active, protectedEntry, recoveryRequired;
};
enum class HistoryResizeStatus { Invalid, CapacityExceeded, Protected, SelectionRequired, ConfirmationRequired, Ready };
struct HistoryResizePlan {
	HistoryResizeStatus status=HistoryResizeStatus::Invalid;
	HistoryCapacityEstimate current{}, requested{};
	std::uint32_t removeHistory=0, removeProfiles=0;
};
// 上限変更を試算する。削除・保存は行わず、選択IDは呼出し側の同一スナップショットに拘束する。
inline HistoryResizePlan planHistoryResize(const HistoryCapacityGeometry& geometry,HistoryLimits current,HistoryLimits requested,const HistoryResizeEntry* entries,std::size_t count,const std::uint32_t* selected=nullptr,std::size_t selectedCount=0){
	HistoryResizePlan r;
	r.current=estimateHistoryCapacity(geometry,current.history,current.profiles);
	r.requested=estimateHistoryCapacity(geometry,requested.history,requested.profiles);
	if(!entries || !count || count>std::numeric_limits<std::uint32_t>::max() || selectedCount>count || (selectedCount && !selected) || !current.profiles || !requested.profiles){ return r; }
	std::uint32_t history=0,profiles=0,active=0,freeHistory=0,freeProfiles=0;
	for(std::size_t i=0;i<count;++i){
		const auto& e=entries[i];
		if(!e.id){ return r; }
		for(std::size_t j=0;j<i;++j){ if(entries[j].id==e.id){ return r; } }
		const bool removable=!e.active && !e.protectedEntry && !e.recoveryRequired;
		if(e.kind==HistoryEntryKind::History){
			if(e.active){ return r; }
			++history; if(removable){ ++freeHistory; }
		}else if(e.kind==HistoryEntryKind::Profile){
			++profiles; if(e.active){ ++active; } if(removable){ ++freeProfiles; }
		}else{ return r; }
	}
	if(active!=1 || history>current.history || profiles>current.profiles || r.current.status==HistoryCapacityStatus::Invalid || r.current.status==HistoryCapacityStatus::Overflow || r.requested.status==HistoryCapacityStatus::Invalid){ return r; }
	if(r.requested.status!=HistoryCapacityStatus::Fits){ r.status=HistoryResizeStatus::CapacityExceeded; return r; }
	if(history>requested.history){ r.removeHistory=history-requested.history; }
	if(profiles>requested.profiles){ r.removeProfiles=profiles-requested.profiles; }
	if(r.removeHistory>freeHistory || r.removeProfiles>freeProfiles){ r.status=HistoryResizeStatus::Protected; return r; }
	std::uint32_t chosenHistory=0,chosenProfiles=0;
	for(std::size_t i=0;i<selectedCount;++i){
		for(std::size_t j=0;j<i;++j){ if(selected[j]==selected[i]){ return r; } }
		const HistoryResizeEntry* entry=nullptr;
		for(std::size_t j=0;j<count;++j){ if(entries[j].id==selected[i]){ entry=entries+j; break; } }
		if(!entry){ return r; }
		if(entry->active || entry->protectedEntry || entry->recoveryRequired){ r.status=HistoryResizeStatus::Protected; return r; }
		if(entry->kind==HistoryEntryKind::History){ ++chosenHistory; }else{ ++chosenProfiles; }
	}
	if(chosenHistory>r.removeHistory || chosenProfiles>r.removeProfiles){ return r; }
	if(chosenHistory!=r.removeHistory || chosenProfiles!=r.removeProfiles){ r.status=HistoryResizeStatus::SelectionRequired; return r; }
	// 削除の確定は別の明示操作で行う。計画自体を削除許可として使用しない。
	if(selectedCount){ r.status=HistoryResizeStatus::ConfirmationRequired; return r; }
	r.status=HistoryResizeStatus::Ready;
	return r;
}
}
