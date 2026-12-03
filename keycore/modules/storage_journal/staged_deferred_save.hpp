#pragma once
#include <deferred_save.hpp>
namespace keycore {
// 予約条件を同期版と共有し、明示的な最新の許可証拠ごとに1ステップだけ実行する。
template<std::size_t Actions,class Store> class StagedDeferredSave : private DeferredSave<Actions,Store> {
	using Base=DeferredSave<Actions,Store>;
	bool started_=false;
	SaveState stop(SaveState result){ if(started_){ this->store_.abortStagedSave(); } started_=false; return this->finish(result); }
	// 下位予約が消失した場合は再予約せず、コミット済みの可能性も保持する。
	SaveState lost(){
		const auto result=this->store_.stagedState();
		if(result==StagedStoreResult::Saved || result==StagedStoreResult::CommitUncertain){ return stop(SaveState::CommitUncertain); }
		if(result==StagedStoreResult::Aborted || result==StagedStoreResult::Denied){ return stop(SaveState::Denied); }
		return stop(SaveState::StorageError);
	}
public:
	using Base::Base;
	using Base::state;
	using Base::pending;
	using Base::request;
	using Base::validate;
	void reset(){ if(started_){ this->store_.abortStagedSave(); } started_=false; Base::reset(); }
	// 通常のpollは予約条件の検査だけを行う。ガードなしの実行要求は拒否する。
	SaveState step(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transactionActive,bool execute){
		if(!pending()){ return state(); }
		if(started_ && !this->store_.stagedPending()){ return lost(); }
		const auto validation=validate(session,now,allowed,idle,transactionActive);
		if(validation!=SaveState::Pending){ return stop(validation); }
		if(execute){ return stop(SaveState::Denied); }
		return state();
	}
	// guardは共有排他取得後にも実行時の物理許可・USB証拠・期限・入力停止を検査する。
	template<class Guard> SaveState stepChecked(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transactionActive,Guard guard){
		if(step(session,now,allowed,idle,transactionActive,false)!=SaveState::Pending){ return state(); }
		StagedStoreResult result;
		if(started_){ result=this->store_.advanceStagedSave(this->map_,guard); }
		else{
			if(this->store_.stagedPending()){ return stop(SaveState::Busy); }
			result=this->store_.beginStagedSave(this->map_,true,true,guard);
			started_=this->store_.stagedPending();
		}
		switch(result){
		case StagedStoreResult::Pending: if(!started_ || !this->store_.stagedPending()){ return lost(); } return state();
		case StagedStoreResult::Saved: return stop(SaveState::Saved);
		case StagedStoreResult::Unchanged: return stop(SaveState::Unchanged);
		case StagedStoreResult::Denied:
		case StagedStoreResult::Aborted: return stop(SaveState::Denied);
		case StagedStoreResult::Busy: return stop(SaveState::Busy);
		case StagedStoreResult::Invalid: return stop(SaveState::Invalid);
		case StagedStoreResult::Conflict: return stop(SaveState::Conflict);
		case StagedStoreResult::CommitUncertain: return stop(SaveState::CommitUncertain);
		default: return stop(SaveState::StorageError);
		}
	}
};
}
