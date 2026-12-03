#pragma once
#include <staged_deferred_save.hpp>
#include <keycore/config_physical_controller.hpp>
namespace keycore {
enum class SaveReadiness : std::uint8_t { Waiting, Ready, Cancel };
struct ApprovedSaveEvidence {
	ConfigPermissionContext context{};
	std::uint32_t now=0;
	SaveReadiness readiness=SaveReadiness::Cancel;
	bool transactionActive=false;
};
// 単一実行文脈専用。controllerとstoreを他の保存処理から操作しない。
// Waitingは入力停止証拠の再取得待ち専用とし、競合や確実な入力再開はCancelにする。
template<std::size_t Actions,class Store,class Target=NoAdditionalSaveTarget> class ApprovedStagedSave {
	StagedDeferredSave<Actions,Store,Target> save_;
	ConfigPhysicalController& controller_;
	std::uint64_t serial_=0,target_=0;
	SaveState finish(SaveState result){ if(!save_.pending() && target_){ controller_.finishSave(); target_=0; } return result; }
public:
	ApprovedStagedSave(DynamicKeymap& map,Store& store,std::uint32_t board,std::uint32_t timeout,ConfigPhysicalController& controller):save_(map,store,board,timeout),controller_(controller){}
	SaveState state() const{ return save_.state(); }
	bool pending() const{ return save_.pending(); }
	bool configureTimeout(std::uint32_t timeout){ return !pending() && state()!=SaveState::CommitUncertain && save_.configureTimeout(timeout); }
	std::uint64_t target() const{ return target_; }
	void reset(){ if(state()!=SaveState::CommitUncertain){ save_.reset(); } controller_.reset(); target_=0; }
	SaveState request(const ApprovedSaveEvidence& e){
		if(pending()){ return SaveState::Busy; }
		if(state()==SaveState::CommitUncertain){ return state(); }
		const bool allowed=serial_!=UINT64_MAX && controller_.poll(e.context,e.now) && controller_.saveState()==ConfigSaveApproval::None;
		const auto result=save_.request(e.context.usb,e.now,allowed,e.readiness==SaveReadiness::Ready,e.transactionActive);
		if(result!=SaveState::Pending){ return result; }
		target_=++serial_;
		if(!controller_.requestSave(e.context,e.now,target_)){ return finish(save_.step(e.context.usb,e.now,false,true,false,false)); }
		return result;
	}
	// 待機中も同一設定・期限・承認状態を検査する。Flash操作は実行しない。
	SaveState poll(const ApprovedSaveEvidence& e){
		if(!pending()){ return state(); }
		const bool allowed=controller_.poll(e.context,e.now) && controller_.saveState()!=ConfigSaveApproval::None;
		return finish(save_.step(e.context.usb,e.now,allowed,e.readiness==SaveReadiness::Waiting || e.readiness==SaveReadiness::Ready,e.transactionActive,false));
	}
	// 排他取得後やIRQ停止中の最終検査にも使用できる。新しい承認を発行しない。
	bool permitted(const ApprovedSaveEvidence& e,std::uint64_t target){
		return target && target==target_ && pending() && e.readiness==SaveReadiness::Ready && !e.transactionActive && controller_.allowsSave(e.context,e.now,target) && save_.validate(e.context.usb,e.now,true,true,false)==SaveState::Pending;
	}
	// evidenceは最新の内部証拠を返し、USB転送完了・物理入力・排他条件も反映する。
	template<class Evidence> SaveState step(Evidence evidence){
		const auto e=evidence();
		if(poll(e)!=SaveState::Pending){ return state(); }
		if(e.readiness!=SaveReadiness::Ready || controller_.saveState()==ConfigSaveApproval::Waiting){ return state(); }
		if(controller_.saveState()==ConfigSaveApproval::Approved && !controller_.claimSave(e.context,e.now,target_)){ return finish(save_.step(e.context.usb,e.now,false,true,false,false)); }
		if(!permitted(e,target_)){ return finish(save_.step(e.context.usb,e.now,false,true,false,false)); }
		const auto target=target_;
		return finish(save_.stepChecked(e.context.usb,e.now,true,true,false,[&](){ return permitted(evidence(),target); }));
	}
};
}
