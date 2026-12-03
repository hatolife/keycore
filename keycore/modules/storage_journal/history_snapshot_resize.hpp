#pragma once
#include "history_snapshot.hpp"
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
	static Info list(const Snapshot& snapshot){
		Info info{};
		for(std::size_t i=0;i<snapshot.count;++i){ info[i]=snapshot.entries[i].info; }
		return info;
	}
public:
	void cancel(){ confirmation_.reset(); proposal_={}; }
	bool pending() const{ return confirmation_.pending(); }
	std::uint64_t pendingId() const{ if(pending()){ return proposal_.id; } return 0; }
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
		if(!proposal_.id || scratch.revision==std::numeric_limits<std::uint32_t>::max()){ cancel(); return S::Invalid; }
		if(scratch.limits.history==requested.history && scratch.limits.profiles==requested.profiles){ cancel(); return S::Unchanged; }
		before_=current; return S::AwaitingConfirmation;
	}
	// 確認を単回消費し、現在の全画像と変更内容が一致する場合だけ保存候補を生成する。
	template<class Validator> HistorySnapshotResizeStatus confirm(const Payload& current,Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,std::uint64_t id,bool explicitlyConfirmed,Payload& candidate,Validator validateImage){
		using S=HistorySnapshotResizeStatus;
		if(!pending() || !explicitlyConfirmed){ cancel(); return S::Invalid; }
		if(current!=before_ || !scratch.decode(current,board,g,validateImage) || context.revision!=scratch.revision){ cancel(); return S::Conflict; }
		const auto info=list(scratch);
		const bool accepted=confirmation_.confirm(id,context,g,scratch.limits,requested,info.data(),scratch.count,selected,selectedCount);
		proposal_={}; if(!accepted){ return S::Conflict; }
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
};
}
