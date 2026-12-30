#pragma once
#include "ram_permission.hpp"
#include <keycore/manager_write_fence.hpp>

namespace sss44 {
// 既存のBasic編集許可と、新規の保存操作に対する物理承認と排他を結ぶ。
class SettingsAccess {
	using Phase=keycore::ConfigSaveApproval;
	using Word=std::uint32_t;
	using Serial=std::uint64_t;
	RamPermission& permission_;
	keycore::ManagerWriteFence fence_;
	keycore::ManagerWriteTarget target_{};
	Serial gesture_=0,ticket_=0,fido_=0;
	bool maySave() const{
		return !fido_ && permission_.write() && permission_.admit(keycore::ManagerOperation::SaveKeymap);
	}
public:
	explicit SettingsAccess(RamPermission& permission):permission_(permission){}
	SettingsAccess(const SettingsAccess&)=delete;
	SettingsAccess& operator=(const SettingsAccess&)=delete;
	bool waiting() const{ return permission_.edit_.saveState()==Phase::Waiting; }
	bool claimed() const{ return ticket_!=0; }
	bool fidoIdle() const{ return !fido_; }
	Word remaining(Word now) const{ return permission_.edit_.saveRemaining(now); }
	void finish(){
		fence_.invalidate();
		if(ticket_){ fence_.finishWrite(ticket_); ticket_=0; }
		if(target_.target){ permission_.edit_.finishSave(); target_={}; }
	}
	bool request(Serial number,Word now){
		const auto c=permission_.context();
		if(target_.target || !number || !maySave()){ return false; }
		target_={c.mode,c.usb,number,keycore::ManagerWriteKind::Save};
		if(!fence_.reserve(target_,c.mode,now) || !permission_.edit_.requestSave(c,now,number)){
			finish(); return false;
		}
		return true;
	}
	// ConfigGestureが予約後の解放・押下・保持を検証する。確定にはその後の全解放も必要。
	bool poll(Serial number,Word now,bool released){
		const auto c=permission_.context();
		if(!maySave() || !number || number!=target_.target || c.mode!=target_.generation || c.usb!=target_.channel ||
			!permission_.edit_.poll(c,now) || !fence_.poll(c.mode,now)){ return false; }
		if(waiting()){ return !ticket_; }
		if(permission_.edit_.saveState()==Phase::Approved){
			if(!released){ return true; }
			if(gesture_==UINT64_MAX || !fence_.physical(++gesture_,c.mode,now) ||
				!permission_.edit_.claimSave(c,now,number)){ return false; }
			ticket_=fence_.beginWrite(target_,true,c.mode,now);
		}
		return released && permitted(number,now);
	}
	bool permitted(Serial number,Word now){
		const auto c=permission_.context();
		return ticket_ && maySave() && number==target_.target && c.mode==target_.generation && c.usb==target_.channel &&
			fence_.canContinue(ticket_,c.mode,now) && permission_.edit_.allowsSave(c,now,number);
	}
	// 物理承認中の割込みは予約を失効させる。書込み開始後は安全な終了までFIDOを拒否する。
	bool beginFido(){
		if(fido_){ return false; }
		fido_=fence_.beginFido();
		return fido_!=0;
	}
	bool endFido(){
		if(!fence_.finishFido(fido_)){ return false; }
		fido_=0; return true;
	}
};
}
