#pragma once
#include "history_snapshot.hpp"
namespace keycore {
enum class HistorySnapshotResizeStatus { Invalid, CapacityExceeded, Protected, SelectionRequired, AwaitingConfirmation, Unchanged, Conflict, Ready };
// 同一個体・接続世代の明示操作でのみ使用する。Flash書込み・物理許可・利用者認証は上位層が担当する。
template<class Snapshot> class HistorySnapshotResize {
public:
	using Payload=typename Snapshot::Payload;
private:
	Payload before_{},after_{};
	bool pending_=false;
	std::uint64_t session_=0, lastId_=0;
public:
	void cancel(){ pending_=false; session_=0; }
	bool pending() const{ return pending_; }
	std::uint64_t pendingId() const{ if(pending_){ return lastId_; } return 0; }
	// 作業領域は呼出し側で確保する。準備は保存も削除も行わない。
	template<class Validator> HistorySnapshotResizeStatus prepare(const Payload& current,Snapshot& scratch,std::uint32_t board,std::uint64_t session,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,Validator validateImage){
		using S=HistorySnapshotResizeStatus;
		cancel();
		if(!session || lastId_==std::numeric_limits<std::uint64_t>::max() || !scratch.decode(current,board,g,validateImage)){ return S::Invalid; }
		std::array<HistoryResizeEntry,std::tuple_size<decltype(scratch.entries)>::value> info{};
		for(std::size_t i=0;i<scratch.count;++i){ info[i]=scratch.entries[i].info; }
		if(!requested.profiles || requested.profiles>info.size() || requested.history>info.size()-requested.profiles){ return S::CapacityExceeded; }
		const auto plan=planHistoryResize(g,scratch.limits,requested,info.data(),scratch.count,selected,selectedCount);
		switch(plan.status){
		case HistoryResizeStatus::CapacityExceeded: return S::CapacityExceeded;
		case HistoryResizeStatus::Protected: return S::Protected;
		case HistoryResizeStatus::SelectionRequired: return S::SelectionRequired;
		case HistoryResizeStatus::ConfirmationRequired: case HistoryResizeStatus::Ready: break;
		default: return S::Invalid;
		}
		if(scratch.limits.history==requested.history && scratch.limits.profiles==requested.profiles){ return S::Unchanged; }
		if(scratch.revision==std::numeric_limits<std::uint32_t>::max()){ return S::Invalid; }
		std::size_t n=0;
		for(std::size_t i=0;i<scratch.count;++i){
			bool remove=false;
			for(std::size_t j=0;j<selectedCount;++j){ if(scratch.entries[i].info.id==selected[j]){ remove=true; break; } }
			if(!remove){ if(n!=i){ scratch.entries[n]=scratch.entries[i]; } ++n; }
		}
		scratch.count=n; scratch.limits=requested; ++scratch.revision;
		if(!scratch.encode(after_,board,g,validateImage)){ return S::Invalid; }
		before_=current; session_=session; ++lastId_; pending_=true;
		return S::AwaitingConfirmation;
	}
	// 確認を単回消費し、現在の全画像が一致する場合だけ保存候補を返す。
	HistorySnapshotResizeStatus confirm(const Payload& current,std::uint64_t session,std::uint64_t id,bool explicitlyConfirmed,Payload& candidate){
		using S=HistorySnapshotResizeStatus;
		const bool wasPending=pending_; const auto preparedSession=session_; cancel();
		if(!wasPending || !explicitlyConfirmed){ return S::Invalid; }
		if(!session || session!=preparedSession || !id || id!=lastId_ || current!=before_){ return S::Conflict; }
		candidate=after_; return S::Ready;
	}
};
}
