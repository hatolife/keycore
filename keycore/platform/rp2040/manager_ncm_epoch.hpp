#pragma once
#include "manager_ncm_frame.hpp"
namespace keycore {
// NCMのデータalternate settingとUSB世代から管理専用の単調世代を作る。
// ドライバー内の旧NTBを引き継がないため、通信開始後の停止・USB世代変化は実ドライバーresetまで再開しない。
class ManagerNcmEpoch {
	std::uint32_t epoch_=1,usb_=0;
	bool observed_=false,usbReady_=false,online_=false,alternate_=false,blocked_=false,exhausted_=false;
	void advance(){ if(epoch_==UINT32_MAX){ exhausted_=true; }else{ ++epoch_; } }
public:
	void reset(){ advance(); observed_=usbReady_=online_=alternate_=blocked_=false; usb_=0; }
	void alternate(bool enabled){
		if(enabled==alternate_){ return; }
		if(!enabled){ blocked_=true; }
		alternate_=enabled; online_=false; advance();
	}
	ManagerNcmLinkState sample(std::uint32_t usb,bool ready){
		if(observed_ && (usb!=usb_ || ready!=usbReady_)){
			if(online_){ blocked_=true; }
			advance();
		}
		observed_=true; usb_=usb; usbReady_=ready;
		online_=!exhausted_ && !blocked_ && usb && ready && alternate_;
		return {epoch_,online_};
	}
};
// 外側の管理タスクが同期済みの世代だけを走査・承認・Flash許可へ渡す。
// USBコールバックからは同期しない。resetとalternate再開がpoll間に完了しても旧許可を再使用しない。
class ManagerNcmSyncedEpoch {
	ManagerNcmLinkState state_{};
public:
	bool sync(ManagerNcmLinkState state){
		const bool changed=state_.generation!=state.generation || state_.ready!=state.ready;
		state_=state; return changed;
	}
	bool allows(ManagerNcmLinkState state) const{ return state.ready && state_.ready && state.generation && state.generation==state_.generation; }
};
}
