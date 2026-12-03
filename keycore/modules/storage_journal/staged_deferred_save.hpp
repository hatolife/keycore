#pragma once
#include <deferred_save.hpp>
namespace keycore {
// KCKMだけを保存する既存構成では追加の拘束対象を持たない。
struct NoAdditionalSaveTarget {
	explicit NoAdditionalSaveTarget(std::uint32_t){}
	template<class Store> bool capture(const DynamicKeymap&,const Store&){ return true; }
	template<class Store> bool matches(const DynamicKeymap&,const Store&) const{ return true; }
};
// 予約条件を同期版と共有し、明示的な最新の許可証拠ごとに1ステップだけ実行する。
// 追加画像を保存する構成ではTargetにその全内容の拘束を明示的に指定する。
template<std::size_t Actions,class Store,class Target=NoAdditionalSaveTarget> class StagedDeferredSave : private DeferredSave<Actions,Store> {
	using Base=DeferredSave<Actions,Store>;
	Target target_;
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
	StagedDeferredSave(DynamicKeymap& map,Store& store,std::uint32_t board,std::uint32_t timeout):Base(map,store,board,timeout),target_(board){}
	using Base::state;
	using Base::pending;
	using Base::configureTimeout;
	SaveState request(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transactionActive){
		const auto result=Base::request(session,now,allowed,idle,transactionActive);
		if(result==SaveState::Pending && !target_.capture(this->map_,this->store_)){ return this->finish(SaveState::Invalid); }
		return result;
	}
	SaveState validate(std::uint32_t session,std::uint32_t now,bool allowed,bool idle,bool transactionActive) const{
		const auto result=Base::validate(session,now,allowed,idle,transactionActive);
		if(result==SaveState::Pending && !target_.matches(this->map_,this->store_)){ return SaveState::Conflict; }
		return result;
	}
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
		// 排他取得後のguardでも予約時の追加画像を照合する。
		auto checked=[&](){ return guard() && target_.matches(this->map_,this->store_); };
		StagedStoreResult result;
		if(started_){ result=this->store_.advanceStagedSave(this->map_,checked); }
		else{
			if(this->store_.stagedPending()){ return stop(SaveState::Busy); }
			result=this->store_.beginStagedSave(this->map_,true,true,checked);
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
