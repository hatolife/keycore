#pragma once
#include <keymap_store.hpp>
#include <reserved_flash.hpp>
namespace keycore {
// 同期保存と分割保存の共有排他を管理する。起動時復元はStartupRestoreの責務とする。
template<std::size_t Actions,class Port> class ReservedKeymapStore {
	using Flash=ReservedFlash<Port>;
	using Store=KeymapStore<Actions,256,Flash>;
	using Result=StagedStoreResult;
	Flash flash_;
	Store store_;
	Result staged_=Result::Idle;
	Result finishStaged(FlashRun run,Result result){
		if(run==FlashRun::Ok){ staged_=result; return staged_; }
		store_.abortSave();
		if(result==Result::Saved || result==Result::CommitUncertain){ staged_=Result::CommitUncertain; }
		else if(run==FlashRun::Busy){ staged_=Result::Busy; }
		else if(run==FlashRun::Invalid){ staged_=Result::Invalid; }
		else{ staged_=Result::StorageError; }
		return staged_;
	}
public:
	ReservedKeymapStore(Port& port,std::uint32_t board):flash_(port,Store::slotBytes()),store_(flash_,board){}
	ReservedKeymapStore(const ReservedKeymapStore&)=delete;
	ReservedKeymapStore& operator=(const ReservedKeymapStore&)=delete;
	bool faulted() const{ return flash_.faulted(); }
	bool stagedPending() const{ return store_.pending(); }
	Result stagedState() const{ return staged_; }
	void abortStagedSave(){ if(stagedPending()){ store_.abortSave(); staged_=Result::Aborted; } }
	// 予約処理は読取りだけを行う。共有排他取得後にも呼出し側の許可を確認する。
	template<class Guard> Result beginStagedSave(const DynamicKeymap& map,bool allowed,bool idle,Guard guard){
		if(stagedPending()){ return Result::Busy; }
		if(!allowed){ staged_=Result::Denied; return staged_; }
		if(!idle){ staged_=Result::Busy; return staged_; }
		Result result=Result::StorageError;
		const auto run=flash_.run([&](Flash&){ if(!guard()){ result=Result::Denied; }else{ result=store_.beginSave(map,true,true); } return true; });
		return finishStaged(run,result);
	}
	// 各段階で排他を取得し直す。排他取得失敗や許可失効時は再予約なしに再開しない。
	template<class Guard> Result advanceStagedSave(const DynamicKeymap& map,Guard guard){
		if(!stagedPending()){ return staged_; }
		Result result=Result::StorageError;
		const auto run=flash_.run([&](Flash&){ result=store_.advanceSave(map,guard); return true; });
		return finishStaged(run,result);
	}
	StoreResult save(const DynamicKeymap& map,bool allowed,bool idle){ return saveChecked(map,allowed,idle,[]{ return StoreResult::Ok; }); }
	// 共有排他取得後に呼出し側の許可を再検査する。IRQとの原子性は呼出し側の責務とする。
	template<class Check> StoreResult saveChecked(const DynamicKeymap& map,bool allowed,bool idle,Check check){
		if(stagedPending()){ return StoreResult::Busy; }
		if(!allowed){ return StoreResult::Denied; }
		if(!idle){ return StoreResult::Busy; }
		StoreResult result=StoreResult::StorageError;
		const auto run=flash_.run([&](Flash&){ result=check(); if(result==StoreResult::Ok){ result=store_.save(map,true,true); } return true; });
		// 排他解除失敗やI/O異常は内部ストアの成功結果より優先する。
		switch(run){
		case FlashRun::Ok: return result;
		case FlashRun::Busy: return StoreResult::Busy;
		case FlashRun::Invalid: return StoreResult::Invalid;
		case FlashRun::Failed:
		case FlashRun::Fault: return StoreResult::StorageError;
		}
		return StoreResult::StorageError;
	}
};
}
