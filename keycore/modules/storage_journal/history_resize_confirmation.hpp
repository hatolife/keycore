#pragma once
#include "history_resize.hpp"
#include <array>
namespace keycore {
struct HistoryResizeContext { std::uint64_t device, session, revision; };
struct HistoryResizeProposal { HistoryResizePlan plan{}; std::uint64_t id=0; };
// 明示確認を同じ個体・接続・設定世代・一覧・変更内容に拘束する。権限判定と保存の排他は呼出し側で行う。
template<std::size_t MaxEntries> class HistoryResizeConfirmation {
	static_assert(MaxEntries>0,"HistoryResizeConfirmation requires entries");
	std::array<HistoryResizeEntry,MaxEntries> entries_{};
	std::array<std::uint32_t,MaxEntries> selected_{};
	HistoryResizeContext context_{};
	HistoryCapacityGeometry geometry_{};
	HistoryLimits current_{},requested_{};
	std::size_t count_=0,selectedCount_=0;
	std::uint64_t serial_=0,pending_=0;
	static bool valid(HistoryResizeContext c){ return c.device && c.session && c.revision; }
	static bool same(HistoryResizeContext a,HistoryResizeContext b){ return a.device==b.device && a.session==b.session && a.revision==b.revision; }
	static bool same(HistoryLimits a,HistoryLimits b){ return a.history==b.history && a.profiles==b.profiles; }
	static bool same(const HistoryCapacityGeometry& a,const HistoryCapacityGeometry& b){ return a.imageBytes==b.imageBytes && a.entryMetadataBytes==b.entryMetadataBytes && a.bankMetadataBytes==b.bankMetadataBytes && a.pageBytes==b.pageBytes && a.sectorBytes==b.sectorBytes && a.reservedBytes==b.reservedBytes; }
	static bool same(const HistoryResizeEntry& a,const HistoryResizeEntry& b){ return a.id==b.id && a.kind==b.kind && a.active==b.active && a.protectedEntry==b.protectedEntry && a.recoveryRequired==b.recoveryRequired; }
public:
	HistoryResizeConfirmation()=default;
	HistoryResizeConfirmation(const HistoryResizeConfirmation&)=delete;
	HistoryResizeConfirmation& operator=(const HistoryResizeConfirmation&)=delete;
	void reset(){ pending_=0; }
	bool pending() const{ return pending_!=0; }
	// 新しい計画を発行すると以前の計画は無効になる。IDは同一インスタンス内で再使用しない。
	HistoryResizeProposal prepare(HistoryResizeContext context,const HistoryCapacityGeometry& geometry,HistoryLimits current,HistoryLimits requested,const HistoryResizeEntry* entries,std::size_t count,const std::uint32_t* selected=nullptr,std::size_t selectedCount=0){
		reset(); HistoryResizeProposal p;
		if(!valid(context) || count>MaxEntries || selectedCount>MaxEntries || serial_==std::numeric_limits<std::uint64_t>::max()){ return p; }
		p.plan=planHistoryResize(geometry,current,requested,entries,count,selected,selectedCount);
		if(p.plan.status!=HistoryResizeStatus::Ready && p.plan.status!=HistoryResizeStatus::ConfirmationRequired){ return p; }
		context_=context; geometry_=geometry; current_=current; requested_=requested; count_=count; selectedCount_=selectedCount;
		for(std::size_t i=0;i<count;++i){ entries_[i]=entries[i]; }
		for(std::size_t i=0;i<selectedCount;++i){ selected_[i]=selected[i]; }
		p.id=pending_=++serial_;
		return p;
	}
	// 確認要求は一度だけ消費する。成功後も呼出し側で原子的反映の直前に権限と世代を再検査する。
	bool confirm(std::uint64_t id,HistoryResizeContext context,const HistoryCapacityGeometry& geometry,HistoryLimits current,HistoryLimits requested,const HistoryResizeEntry* entries,std::size_t count,const std::uint32_t* selected=nullptr,std::size_t selectedCount=0){
		const auto pending=pending_; reset();
		if(!pending || pending!=id || !same(context_,context) || !same(geometry_,geometry) || !same(current_,current) || !same(requested_,requested) || !entries || count!=count_ || selectedCount!=selectedCount_ || (selectedCount && !selected)){ return false; }
		for(std::size_t i=0;i<count;++i){ if(!same(entries_[i],entries[i])){ return false; } }
		for(std::size_t i=0;i<selectedCount;++i){ if(selected_[i]!=selected[i]){ return false; } }
		const auto p=planHistoryResize(geometry,current,requested,entries,count,selected,selectedCount);
		return p.status==HistoryResizeStatus::Ready || p.status==HistoryResizeStatus::ConfirmationRequired;
	}
};
}
