#pragma once
#include <history_snapshot_resize.hpp>
#include <history_store.hpp>
namespace keycore {
struct HistoryManagerCapacity {
	HistoryResizePlan plan{};
	std::uint32_t reservedBytes=0,fixedBytes=0,maxEntries=0;
	std::int64_t minimumDeltaBytes=0;
	bool fixedLimitExceeded=false,deltaKnown=false;
};
struct HistoryManagerEntry {
	HistoryResizeEntry info{};
	std::uint8_t nameLength=0;
	std::array<std::uint8_t,32> name{};
	bool removable() const{ return !info.active && !info.protectedEntry && !info.recoveryRequired; }
};
// Managerの表示用データ。生のキーマップ画像や認証情報を返さない。
template<class Snapshot> struct HistoryManagerView {
	static constexpr std::size_t MaxEntries=std::tuple_size<decltype(Snapshot::entries)>::value;
	HistoryManagerCapacity capacity{};
	HistoryLimits limits{},requested{};
	std::uint32_t revision=0;
	std::size_t count=0;
	std::array<HistoryManagerEntry,MaxEntries> entries{};
	std::uint64_t proposal=0;
	HistorySnapshotResizeStatus status=HistorySnapshotResizeStatus::Invalid;
};
// 保存開始までにManagerWriteCoordinatorによる対象拘束・認証・物理承認を済ませる。全操作は単一実行文脈で排他する。
template<class Snapshot,class Store> class HistoryManagerResize {
public:
	using View=HistoryManagerView<Snapshot>;
	using Payload=typename Snapshot::Payload;
	using S=HistorySnapshotResizeStatus;
	using R=HistoryStoreResult;
private:
	Store& store_;
	HistorySnapshotResize<Snapshot> resize_;
	// 確定画像を読み込んだ後の表示・予約生成を共用する。
	template<class Validator> void prepareLoaded(Snapshot& scratch,const Payload& image,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,View& view,Validator validator){
		view.limits=scratch.limits; view.requested=requested; view.revision=scratch.revision; view.count=scratch.count;
		for(std::size_t i=0;i<scratch.count;++i){ const auto& e=scratch.entries[i]; view.entries[i]={e.info,e.nameLength,e.name}; }
		view.status=resize_.prepare(image,scratch,board,context,g,requested,selected,selectedCount,validator);
		view.capacity.plan=resize_.plan();
		// 変更なしの場合も現在/要求値の試算を表示する。
		if(view.status==S::Unchanged){ view.capacity.plan.current=estimateHistoryCapacity(g,view.limits.history,view.limits.profiles); view.capacity.plan.requested=view.capacity.plan.current; view.capacity.plan.status=HistoryResizeStatus::Ready; }
		view.capacity.reservedBytes=g.reservedBytes; view.capacity.fixedBytes=static_cast<std::uint32_t>(2*Store::bankBytes()); view.capacity.maxEntries=View::MaxEntries;
		view.capacity.fixedLimitExceeded=!requested.profiles || requested.profiles>View::MaxEntries || requested.history>View::MaxEntries-requested.profiles;
		view.capacity.deltaKnown=view.capacity.plan.current.requiredBytes && view.capacity.plan.requested.requiredBytes;
		if(view.capacity.deltaKnown){ view.capacity.minimumDeltaBytes=static_cast<std::int64_t>(view.capacity.plan.requested.requiredBytes)-view.capacity.plan.current.requiredBytes; }
		view.proposal=resize_.pendingId();
	}
public:
	explicit HistoryManagerResize(Store& store):store_(store){}
	void cancel(){ resize_.cancel(); }
	// 一覧だけを取得する。保存予約は作成せず、既存の確認番号も変更しない。
	template<class Validator,class ReadGuard> bool listCommitted(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,View& view,Validator validator,ReadGuard readGuard){
		view={};
		if(!context.device || !context.session || !context.revision || !readGuard() || !store_.load(scratch,board,g,validator) || context.revision!=scratch.revision){ return false; }
		view.limits=view.requested=scratch.limits; view.revision=scratch.revision; view.count=scratch.count;
		for(std::size_t i=0;i<scratch.count;++i){ const auto& e=scratch.entries[i]; view.entries[i]={e.info,e.nameLength,e.name}; }
		view.capacity.plan.current=estimateHistoryCapacity(g,view.limits.history,view.limits.profiles);
		view.capacity.plan.requested=view.capacity.plan.current; view.capacity.plan.status=HistoryResizeStatus::Ready;
		view.capacity.reservedBytes=g.reservedBytes; view.capacity.fixedBytes=static_cast<std::uint32_t>(2*Store::bankBytes()); view.capacity.maxEntries=View::MaxEntries;
		view.capacity.deltaKnown=true; view.status=S::Unchanged;
		if(!readGuard()){ view={}; return false; }
		return true;
	}
	// 読取り権限は毎回検査する。snapshot、画像は呼出し側の静的作業領域を使用する。
	template<class Validator,class ReadGuard> bool prepare(Snapshot& scratch,Payload& image,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,View& view,Validator validator,ReadGuard readGuard){
		view={}; cancel();
		if(!readGuard() || !store_.load(scratch,board,g,validator) || context.revision!=scratch.revision || !scratch.encode(image,board,g,validator)){ return false; }
		prepareLoaded(scratch,image,board,context,g,requested,selected,selectedCount,view,validator);
		if(!readGuard()){ view={}; cancel(); return false; }
		return true;
	}
	// 変更対象に対する明示確認と、信頼済み実行権限の両方を必要とする。
	template<class Validator,class WriteGuard> R confirm(Snapshot& scratch,Payload& image,Payload& candidate,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,std::uint64_t proposal,bool confirmed,Validator validator,WriteGuard writeGuard){
		if(!writeGuard()){ cancel(); return R::Denied; }
		if(!store_.load(scratch,board,g,validator) || !scratch.encode(image,board,g,validator)){ cancel(); return R::StorageError; }
		if(resize_.confirm(image,scratch,board,context,g,requested,selected,selectedCount,proposal,confirmed,candidate,validator)!=S::Ready){ return R::Conflict; }
		return store_.beginUpdate(image,candidate,scratch,board,g,validator,writeGuard);
	}
	// 個別操作も容量変更と同じ保留枠を使用する。読み取りだけで保存を予約しない。
	template<class Validator,class ReadGuard> bool prepareEdit(Snapshot& scratch,Payload& image,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,const HistoryEditRequest& request,HistoryEditStatus& status,std::uint64_t& proposal,Validator validator,ReadGuard readGuard){
		status=HistoryEditStatus::Invalid; proposal=0; cancel();
		if(!readGuard() || !store_.load(scratch,board,g,validator) || context.revision!=scratch.revision || !scratch.encode(image,board,g,validator)){ return false; }
		status=resize_.prepareEdit(image,scratch,board,context,g,request,validator); proposal=resize_.pendingId();
		if(!readGuard()){ status=HistoryEditStatus::Invalid; proposal=0; cancel(); return false; }
		return true;
	}
	// 書込み許可は上位の操作対象に拘束する。現用画像の切替時は別途RAM反映との整合を保証する。
	template<class Validator,class WriteGuard> R confirmEdit(Snapshot& scratch,Payload& image,Payload& candidate,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,const HistoryEditRequest& request,std::uint64_t proposal,bool confirmed,Validator validator,WriteGuard writeGuard){
		if(!writeGuard()){ cancel(); return R::Denied; }
		if(!store_.load(scratch,board,g,validator) || !scratch.encode(image,board,g,validator)){ cancel(); return R::StorageError; }
		if(resize_.confirmEdit(image,scratch,board,context,g,request,proposal,confirmed,candidate,validator)!=HistoryEditStatus::Ready){ return R::Conflict; }
		return store_.beginUpdate(image,candidate,scratch,board,g,validator,writeGuard);
	}
	// 追加の全画像バッファを確保せず、現在画像と確認用バッファを再利用する。
	template<class Validator,class ReadGuard> bool prepareCompact(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,View& view,Validator validator,ReadGuard readGuard){
		view={}; cancel();
		if(!readGuard() || !store_.inspectCommitted(scratch,board,g,validator,[&](const Payload& current){
			if(context.revision!=scratch.revision){ return false; }
			prepareLoaded(scratch,current,board,context,g,requested,selected,selectedCount,view,validator); return true;
		}) || !readGuard()){ view={}; cancel(); return false; }
		return true;
	}
	template<class Validator,class ReadGuard> bool prepareEditCompact(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,const HistoryEditRequest& request,HistoryEditStatus& status,std::uint64_t& proposal,Validator validator,ReadGuard readGuard){
		status=HistoryEditStatus::Invalid; proposal=0; cancel();
		if(!readGuard() || !store_.inspectCommitted(scratch,board,g,validator,[&](const Payload& current){
			if(context.revision!=scratch.revision){ return false; }
			status=resize_.prepareEdit(current,scratch,board,context,g,request,validator); proposal=resize_.pendingId(); return true;
		}) || !readGuard()){ status=HistoryEditStatus::Invalid; proposal=0; cancel(); return false; }
		return true;
	}
	template<class Validator,class WriteGuard> R confirmCompact(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,HistoryLimits requested,const std::uint32_t* selected,std::size_t selectedCount,std::uint64_t proposal,bool confirmed,Validator validator,WriteGuard writeGuard){
		const auto result=store_.beginGeneratedUpdate(scratch,board,g,validator,writeGuard,[&](const Payload& current){ return resize_.confirmCompact(current,scratch,board,context,g,requested,selected,selectedCount,proposal,confirmed,validator); });
		cancel(); return result;
	}
	template<class Validator,class WriteGuard> R confirmEditCompact(Snapshot& scratch,std::uint32_t board,HistoryResizeContext context,const HistoryCapacityGeometry& g,const HistoryEditRequest& request,std::uint64_t proposal,bool confirmed,Validator validator,WriteGuard writeGuard){
		const auto result=store_.beginGeneratedUpdate(scratch,board,g,validator,writeGuard,[&](const Payload& current){ return resize_.confirmEditCompact(current,scratch,board,context,g,request,proposal,confirmed,validator); });
		cancel(); return result;
	}
};
}
