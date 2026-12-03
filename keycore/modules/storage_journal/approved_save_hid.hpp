#pragma once
#include <approved_staged_save.hpp>
#include <save_feature.hpp>
#include <save_hid_completion.hpp>
namespace keycore {
// 承認フローの証拠待ちを既存のHID予約・結果照会に接続する。通常pollではFlashを操作しない。
template<std::size_t Actions,class Flow,class Current> class ApprovedSaveAdapter {
	KeymapTransaction<Actions>& tx_;
	Flow& flow_;
	Current& current_;
	SaveState result_=SaveState::Idle;
	bool tracked_=false;
	SaveState remember(SaveState state){ result_=state; tracked_=state==SaveState::Pending; return state; }
	ApprovedSaveEvidence current(std::uint32_t session,bool transactionActive){
		auto e=current_(); e.transactionActive=e.transactionActive || transactionActive || tx_.active();
		if(e.context.usb!=session){ e.context.eligible=false; }
		return e;
	}
public:
	ApprovedSaveAdapter(KeymapTransaction<Actions>& tx,Flow& flow,Current& current):tx_(tx),flow_(flow),current_(current){}
	SaveState state() const{ if(tracked_ || flow_.state()==SaveState::CommitUncertain){ return flow_.state(); } return result_; }
	bool pending() const{ return state()==SaveState::Pending; }
	void reset(){ flow_.reset(); remember(flow_.state()); }
	SaveState request(std::uint32_t session,std::uint32_t,bool allowed,bool idle,bool transactionActive){
		if(pending()){ return SaveState::Busy; }
		if(state()==SaveState::CommitUncertain){ return state(); }
		if(!allowed){ return remember(SaveState::Denied); }
		if(!idle || transactionActive){ return remember(SaveState::Busy); }
		return remember(flow_.requestSave(current(session,transactionActive)));
	}
	// 編集用のallowed/idleは保存承認とは別であり、最新の信頼済み証拠を直接検査する。
	SaveState step(std::uint32_t session,std::uint32_t,bool,bool,bool transactionActive,bool execute){
		auto e=current(session,transactionActive); if(execute){ e.readiness=SaveReadiness::Cancel; }
		flow_.sessionAllowed(e); return state();
	}
	// USB完了証拠と最新の実ボードガードを毎回検査する。ガード失効は安全側に取消す。
	template<class Guard> SaveState stepChecked(std::uint32_t session,std::uint32_t,bool,bool,bool transactionActive,Guard guard){
		if(!pending()){ return state(); }
		flow_.step([&](){ auto e=current(session,transactionActive); if(!guard()){ e.readiness=SaveReadiness::Cancel; } return e; });
		return state();
	}
};
// 単一実行文脈で使用する。初回承認待ち開始は信頼済み本体制御だけに公開する。
// currentは毎回の実走査・接続/モード・認証状態等の最新証拠を返す。ホスト入力を証拠にしない。
template<std::size_t Actions,class Store,class Flow,class Current,class Completion> class ApprovedSaveHid {
	using Adapter=ApprovedSaveAdapter<Actions,Flow,Current>;
	using Feature=SaveFeature<Actions,Store,Adapter>;
	KeymapTransaction<Actions>& tx_;
	Flow& flow_;
	Current& current_;
	Adapter adapter_;
	Feature feature_;
	SaveHidCompletion<Feature,Completion> hid_;
	ApprovedSaveEvidence current(){ auto e=current_(); e.transactionActive=e.transactionActive || tx_.active(); return e; }
	void poll(const ApprovedSaveEvidence& e){ hid_.poll(e.context.usb,e.now,flow_.mayEdit(e),e.readiness==SaveReadiness::Ready); }
public:
	ApprovedSaveHid(Configuration& config,KeymapTransaction<Actions>& tx,Flow& flow,Current& current,Completion& completion,std::uint32_t board):tx_(tx),flow_(flow),current_(current),adapter_(tx,flow,current),feature_(config,tx,adapter_,board),hid_(feature_,completion,board){}
	void reset(){ hid_.reset(); }
	void poll(){ poll(current()); }
	bool beginSession(){ poll(); return flow_.beginSession(current()); }
	bool set(const std::uint8_t* data,std::size_t size){
		const auto e=current(); return hid_.set(data,size,e.context.usb,e.now,flow_.mayEdit(e),e.readiness==SaveReadiness::Ready);
	}
	std::size_t get(std::uint8_t interfaceNumber,std::uint8_t* data,std::size_t size){
		poll(); return hid_.get(interfaceNumber,data,size,current().context.usb);
	}
	// 外側タスク専用。承認待ち・証拠不足ではUSB完了証拠を消費しない。
	template<class Guard> bool executeChecked(bool transportIdle,Guard guard){
		poll(); const auto e=current();
		if(!adapter_.pending() || flow_.waiting() || e.readiness!=SaveReadiness::Ready || !flow_.sessionAllowed(e)){ return false; }
		return hid_.executeChecked(e.context.usb,e.now,true,true,transportIdle,guard);
	}
};
}
