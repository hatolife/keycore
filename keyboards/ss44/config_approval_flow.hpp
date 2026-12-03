#pragma once
#include "local_physical.hpp"
#include <approved_staged_save.hpp>
namespace ss44 {
// 信頼済みの本体制御から使用する。初回待機の開始をホスト要求へ直接公開しない。
// beforeScan/afterScanは実走査の前後に単一実行文脈で呼ぶ。物理証拠以外で承認を発行しない。
template<class Master,std::size_t Actions,class Store,class Target=keycore::NoAdditionalSaveTarget> class ConfigApprovalFlow {
	using Evidence=keycore::ApprovedSaveEvidence;
	using State=keycore::SaveState;
	using Approval=keycore::ConfigSaveApproval;
	Master& master_;
	std::uint32_t keys_, waitMs_;
	const std::uint32_t allowed_;
	const bool external_;
	keycore::ConfigPhysicalController controller_;
	keycore::ApprovedStagedSave<Actions,Store,Target> save_;
	keycore::ConfigPermissionContext initial_{};
	std::uint32_t began_=0,last_=0,capture_=0,scanTime_=0,operationSerial_=0,operation_=0,operationSince_=0;
	bool operationApproved_=false,operationTransaction_=false;
	bool waiting_=false,scanArmed_=false;
	void capture(std::uint32_t mask){ if(mask!=capture_){ if(!external_){ master_.requestLocalCapture(mask); } capture_=mask; scanArmed_=false; } }
	void stopInitial(){ waiting_=false; controller_.interruptGesture(); capture(0); }
	void stopOperation(){ if(operation_){ operation_=0; operationApproved_=operationTransaction_=false; controller_.interruptGesture(); capture(0); } }
	bool eligible(const Evidence& e) const{ return e.context.eligible && e.context.usb && e.context.mode; }
	void refresh(const Evidence& e){
		if(!eligible(e)){
			stopInitial(); stopOperation(); auto denied=e; denied.context.eligible=false; save_.poll(denied); controller_.reset(); capture(0); return;
		}
		if(waiting_){
			if(e.transactionActive || e.context.usb!=initial_.usb || e.context.mode!=initial_.mode || e.now-last_>=0x80000000u || e.now-began_>=waitMs_){ stopInitial(); return; }
			last_=e.now; capture(keys_); return;
		}
		if(operation_){
			if(!controller_.poll(e.context,e.now) || e.now-operationSince_>=waitMs_ || e.transactionActive!=operationTransaction_ || e.readiness==keycore::SaveReadiness::Cancel){ stopOperation(); return; }
			if(operationApproved_){ capture(0); }else{ capture(keys_); }
			return;
		}
		if(save_.pending()){ save_.poll(e); }
		else{ controller_.poll(e.context,e.now); }
		if(save_.pending() && controller_.saveState()==Approval::Waiting){ capture(keys_); }
		else{ capture(0); }
	}
public:
	ConfigApprovalFlow(Master& master,keycore::DynamicKeymap& map,Store& store,std::uint32_t board,keycore::ConfigGestureSpec spec,std::uint32_t allowed,std::uint32_t waitMs=30000,std::uint32_t sessionMs=300000,std::uint32_t saveMs=30000,bool external=false,std::uint32_t maxGap=5):master_(master),keys_(spec.keys),waitMs_(waitMs),allowed_(allowed),external_(external),controller_(spec,allowed,sessionMs,saveMs,maxGap),save_(map,store,board,saveMs,controller_){}
	bool valid() const{ return allowed_ && !(keys_&~allowed_) && waitMs_>=1000u && waitMs_<=30000u && controller_.valid(); }
	// 保護設定変更の適用境界。予約中と結果不明時の変更は禁止し、全承認を失効させる。
	bool configure(keycore::ConfigGestureSpec spec,std::uint32_t waitMs,std::uint32_t sessionMs,std::uint32_t saveMs){
		if(operation_ || save_.pending() || state()==State::CommitUncertain || !keycore::ConfigGesture::validSpec(spec,allowed_) || !keycore::ConfigTimedPermission::validDurations(sessionMs,saveMs) || waitMs<1000u || waitMs>30000u || waitMs<=spec.holdMs+100u || saveMs<=spec.holdMs+100u){ return false; }
		if(!save_.configureTimeout(saveMs)){ return false; }
		reset(); keys_=spec.keys; waitMs_=waitMs; return controller_.configure(spec,sessionMs,saveMs);
	}
	bool beginSession(const Evidence& e){
		refresh(e);
		if(!valid() || !eligible(e) || e.transactionActive || waiting_ || save_.pending() || save_.state()==State::CommitUncertain || controller_.poll(e.context,e.now)){ return false; }
		controller_.reset(); initial_=e.context; began_=last_=e.now; waiting_=true; capture(keys_); return true;
	}
	void reset(){ waiting_=scanArmed_=false; stopOperation(); capture(0); save_.reset(); }
	// 明示ロックは未完了予約を拒否し、確定結果やCommitUncertainを消さない。
	void cancel(Evidence e){ e.context.eligible=false; refresh(e); scanArmed_=false; }
	bool waiting() const{ return waiting_ || (operation_ && !operationApproved_) || (save_.pending() && controller_.saveState()==Approval::Waiting); }
	bool operationPending() const{ return operation_!=0; }
	bool operationApproved() const{ return operation_ && operationApproved_; }
	// 候補を固定した通信層からのみ予約する。追加の物理操作を一つの内部番号に拘束する。
	std::uint32_t requestOperation(const Evidence& e){
		refresh(e);
		if(operation_ || waiting_ || save_.pending() || state()==State::CommitUncertain || operationSerial_==UINT32_MAX || e.readiness!=keycore::SaveReadiness::Ready || !eligible(e) || !controller_.poll(e.context,e.now)){ return 0; }
		operation_=++operationSerial_; operationSince_=e.now; operationApproved_=false; operationTransaction_=e.transactionActive;
		controller_.interruptGesture(); capture(keys_); return operation_;
	}
	// 0は失効、1は待機、2は物理承認と全入力停止が成立。
	std::uint8_t operationStatus(const Evidence& e,std::uint32_t id){
		refresh(e);
		if(!id || id!=operation_){ return 0; }
		if(operationApproved_ && e.readiness==keycore::SaveReadiness::Ready){ return 2; }
		return 1;
	}
	bool consumeOperation(const Evidence& e,std::uint32_t id){
		const bool allowed=operationStatus(e,id)==2; stopOperation(); return allowed;
	}
	void cancelOperation(){ stopOperation(); }
	State state() const{ return save_.state(); }
	bool readyToSave() const{ return save_.pending() && !waiting_ && (controller_.saveState()==Approval::Approved || controller_.saveState()==Approval::Active); }
	// IRQ停止中にも予約対象と現在の証拠を検査する。保存処理や予約解除は呼ばない。
	bool writePermitted(const Evidence& e){ return save_.permitted(e,save_.target()); }
	// 通知専用の参照。許可更新や予約操作を行わない。
	std::uint32_t noticeRemaining(std::uint32_t now) const{
		if(waiting_){ if(now-began_>=waitMs_){ return 0; } return waitMs_-(now-began_); }
		if(operation_){ if(now-operationSince_>=waitMs_){ return 0; } const auto time=waitMs_-(now-operationSince_); return std::min(time,controller_.remaining(now)); }
		if(save_.pending()){ return controller_.saveRemaining(now); }
		return controller_.remaining(now);
	}
	std::uint32_t remaining(const Evidence& e){ refresh(e); if(waiting_){ return waitMs_-(e.now-began_); } if(operation_){ return noticeRemaining(e.now); } if(save_.pending()){ return controller_.saveRemaining(e.now); } return controller_.remaining(e.now); }
	bool sessionAllowed(const Evidence& e){ refresh(e); return eligible(e) && controller_.poll(e.context,e.now); }
	// 編集権限のみを返す。入力停止・通信完了・一括取引の排他は呼出し側で別途検査する。
	bool mayEdit(const Evidence& e){ return sessionAllowed(e) && !waiting_ && !operation_ && !save_.pending() && save_.state()!=State::CommitUncertain; }
	State requestSave(const Evidence& e){
		refresh(e); if(!eligible(e) || waiting_ || operation_){ return State::Denied; }
		const auto result=save_.request(e); refresh(e); return result;
	}
	// 操作単位と時間制限/保存の物理承認を同じ入力に対して重複発行しない。
	bool sampleGesture(const Evidence& e,std::uint32_t raw,std::uint32_t stable){
		if(operation_){
			if(operationApproved_ || !controller_.sampleOperation(e.context,raw,stable,e.now)){ return false; }
			operationApproved_=true; capture(0); return true;
		}
		const bool accepted=controller_.sample(e.context,raw,stable,e.now);
		if(accepted && waiting_){ stopInitial(); }
		return accepted;
	}
	void beforeScan(const Evidence& e){ refresh(e); if(external_){ return; } master_.requestLocalCapture(capture_); scanTime_=e.now; scanArmed_=capture_!=0; }
	bool afterScan(const Evidence& e){
		if(external_){ return false; }
		const bool armed=scanArmed_; scanArmed_=false; refresh(e);
		if(!armed || !capture_ || e.now-scanTime_>5u){ controller_.interruptGesture(); return false; }
		LocalPhysicalSample sample;
		if(!master_.takeLocalPhysical(e.now,sample) || sample.now!=scanTime_){ controller_.interruptGesture(); return false; }
		const bool accepted=sampleGesture(e,sample.raw,sample.stable);
		refresh(e); return accepted;
	}
	// 専用入力源はボードの実測サンプルからのみ呼ぶ。マトリクスのキー番号とは別空間とする。
	bool sampleExternal(const Evidence& e,std::uint32_t raw,std::uint32_t stable){
		if(!external_){ return false; }
		refresh(e);
		if(!capture_){ return false; }
		const bool accepted=sampleGesture(e,raw,stable);
		refresh(e); return accepted;
	}
	// Flash実行はUSB転送完了等の証拠を持つ外側タスクからだけ呼ぶ。
	template<class Current> State step(Current current){
		refresh(current()); if(waiting_ || operation_ || scanArmed_){ return state(); }
		const auto result=save_.step(current); refresh(current()); return result;
	}
};
}
