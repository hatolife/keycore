#pragma once
#include "history_snapshot_edit.hpp"
#include "history_resize_confirmation.hpp"
namespace keycore {
enum class HistorySnapshotResizeStatus { Invalid, CapacityExceeded, Protected, SelectionRequired, AwaitingConfirmation, Unchanged, Conflict, Ready };
// 既存の確認拘束に全画像の照合を追加する。Flash書込み・物理許可・利用者認証は上位層が担当する。
template<class Snapshot> class HistorySnapshotResize {
public:
	using Payload=typename Snapshot::Payload;
private:
	static constexpr std::size_t MaxEntries=std::tuple_size<decltype(Snapshot::entries)>::value;
	using Info=std::array<HistoryResizeEntry,MaxEntries>;
	HistoryResizeConfirmation<MaxEntries> confirmation_;
	HistoryResizeProposal proposal_{};
	Payload before_{};
	HistoryEditRequest edit_{};
	HistoryResizeContext editContext_{};
	HistoryCapacityGeometry editGeometry_{};
	std::uint64_t serial_=0,pending_=0;
	bool editing_=false;
	static bool same(HistoryResizeContext a,HistoryResizeContext b){ return a.device==b.device && a.session==b.session && a.revision==b.revision; }
	static bool same(const HistoryCapacityGeometry& a,const HistoryCapacityGeometry& b){ return a.imageBytes==b.imageBytes && a.entryMetadataBytes==b.entryMetadataBytes && a.bankMetadataBytes==b.bankMetadataBytes && a.pageBytes==b.pageBytes && a.sectorBytes==b.sectorBytes && a.reservedBytes==b.reservedBytes; }
	static bool same(const HistoryEditRequest& a,const HistoryEditRequest& b){ return a.kind==b.kind && a.id==b.id && a.evict==b.evict && a.protection==b.protection && a.nameLength==b.nameLength && a.name==b.name; }
	static Info list(const Snapshot& snapshot){
		Info info{};
		for(std::size_t i=0;i<snapshot.count;++i){ info[i]=snapshot.entries[i].info; }
		return info;
	}
public:
	void cancel(){ confirmation_.reset(); proposal_={}; pending_=0; editing_=false; }
	bool pending() const{ return pending_!=0; }
	std::uint64_t pendingId() const{ return pending_; }
	HistoryResizePlan plan() const{ return proposal_.plan; }
	// 準備時に保存・削除は行わない。容量試算はplanから取得する。
	template<class Validator> HistorySnapshotResizeStatus prepare(const Payload& current,Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,Validator validateImage){
		using S=HistorySnapshotResizeStatus;
		cancel();
		if(!context.device || !context.session || !scratch.decode(current,board,g,validateImage) || context.revision!=scratch.revision || !requested.profiles){ return S::Invalid; }
		const auto info=list(scratch);
		if(requested.profiles>MaxEntries || requested.history>MaxEntries-requested.profiles){ proposal_.plan=planHistoryResize(g,scratch.limits,requested,info.data(),scratch.count,selected,selectedCount); return S::CapacityExceeded; }
		proposal_=confirmation_.prepare(context,g,scratch.limits,requested,info.data(),scratch.count,selected,selectedCount);
		switch(proposal_.plan.status){
		case HistoryResizeStatus::CapacityExceeded: return S::CapacityExceeded;
		case HistoryResizeStatus::Protected: return S::Protected;
		case HistoryResizeStatus::SelectionRequired: return S::SelectionRequired;
		case HistoryResizeStatus::ConfirmationRequired: case HistoryResizeStatus::Ready: break;
		default: return S::Invalid;
		}
		if(serial_==UINT64_MAX || !proposal_.id || scratch.revision==std::numeric_limits<std::uint32_t>::max()){ cancel(); return S::Invalid; }
		if(scratch.limits.history==requested.history && scratch.limits.profiles==requested.profiles){ cancel(); return S::Unchanged; }
		before_=current; pending_=++serial_; return S::AwaitingConfirmation;
	}
	// 確認を単回消費し、現在の全画像と変更内容が一致する場合だけ保存候補を生成する。
	template<class Validator> HistorySnapshotResizeStatus confirm(const Payload& current,Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,std::uint64_t id,bool explicitlyConfirmed,Payload& candidate,Validator validateImage){
		using S=HistorySnapshotResizeStatus;
		if(!pending() || editing_ || !explicitlyConfirmed){ cancel(); return S::Invalid; }
		if(id!=pending_ || &current==&candidate){ cancel(); return S::Conflict; }
		if(current!=before_ || !scratch.decode(current,board,g,validateImage) || context.revision!=scratch.revision){ cancel(); return S::Conflict; }
		const auto info=list(scratch);
		const bool accepted=confirmation_.confirm(proposal_.id,context,g,scratch.limits,requested,info.data(),scratch.count,selected,selectedCount);
		cancel(); if(!accepted){ return S::Conflict; }
		std::size_t n=0;
		for(std::size_t i=0;i<scratch.count;++i){
			bool remove=false;
			for(std::size_t j=0;j<selectedCount;++j){ if(scratch.entries[i].info.id==selected[j]){ remove=true; break; } }
			if(!remove){ if(n!=i){ scratch.entries[n]=scratch.entries[i]; } ++n; }
		}
		scratch.count=n; scratch.limits=requested; ++scratch.revision;
		if(!scratch.encode(candidate,board,g,validateImage)){ return S::Invalid; }
		return S::Ready;
	}
	// 容量変更と個別編集で確認用の全画像と連番を共有し、同時に一件だけ保留する。
	template<class Validator> HistoryEditStatus prepareEdit(const Payload& current,Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,const HistoryEditRequest& request,Validator validator){
		using E=HistoryEditStatus;
		cancel();
		if(!context.device || !context.session || !context.revision || context.revision>UINT32_MAX || serial_==UINT64_MAX){ return E::Invalid; }
		const auto status=HistorySnapshotEdit<Snapshot>::build(current,scratch,board,static_cast<std::uint32_t>(context.revision),g,request,before_,validator);
		if(status!=E::Ready){ return status; }
		before_=current; edit_=request; editContext_=context; editGeometry_=g; editing_=true; pending_=++serial_;
		return E::Ready;
	}
	// 確認は失敗時も消費し、全画像と操作内容を照合してから候補を再生成する。
	template<class Validator> HistoryEditStatus confirmEdit(const Payload& current,Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,const HistoryEditRequest& request,std::uint64_t id,bool confirmed,Payload& candidate,Validator validator){
		using E=HistoryEditStatus;
		const bool active=pending() && editing_;
		const bool accepted=active && id==pending_ && same(editContext_,context) && same(editGeometry_,g) && same(edit_,request) && current==before_;
		cancel();
		if(!active || !confirmed){ return E::Invalid; }
		if(!accepted){ return E::Conflict; }
		return HistorySnapshotEdit<Snapshot>::build(current,scratch,board,static_cast<std::uint32_t>(context.revision),g,request,candidate,validator);
	}
	// 確認消費後は全画像照合バッファを保存候補として再利用する。返却ポインタは次の操作までのみ有効とする。
	template<class Validator> const Payload* confirmCompact(const Payload& current,Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,std::uint64_t id,bool confirmed,Validator validator){
		if(confirm(current,scratch,board,context,g,requested,selected,selectedCount,id,confirmed,before_,validator)!=HistorySnapshotResizeStatus::Ready){ return nullptr; }
		return &before_;
	}
	template<class Validator> const Payload* confirmEditCompact(const Payload& current,Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,const HistoryEditRequest& request,std::uint64_t id,bool confirmed,Validator validator){
		if(confirmEdit(current,scratch,board,context,g,request,id,confirmed,before_,validator)!=HistoryEditStatus::Ready){ return nullptr; }
		return &before_;
	}
};
}
