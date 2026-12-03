#pragma once
#include "config_gesture.hpp"
#include "config_timed_permission.hpp"
namespace keycore {
// ローカル走査からのみ操作を発行する。保存予約の開始時には、それまでの押下を承認に流用しない。
class ConfigPhysicalController {
	ConfigGesture gesture_;
	ConfigTimedPermission permit_;
	std::uint32_t usb_=0,mode_=0;
	const std::uint32_t allowed_;
	bool context(const ConfigPermissionContext& c){
		if(!c.eligible || !c.usb || !c.mode || c.usb!=usb_ || c.mode!=mode_){ reset(); usb_=c.usb; mode_=c.mode; }
		return c.eligible && c.usb && c.mode;
	}
public:
	ConfigPhysicalController(ConfigGestureSpec spec,std::uint32_t allowed,std::uint32_t sessionMs=300000,std::uint32_t saveMs=30000,std::uint32_t maxGap=5):gesture_(spec,allowed,maxGap),permit_(sessionMs,saveMs),allowed_(allowed){}
	bool valid() const{ return gesture_.valid() && permit_.valid(); }
	bool configure(ConfigGestureSpec spec,std::uint32_t sessionMs,std::uint32_t saveMs){
		if(!ConfigGesture::validSpec(spec,allowed_) || !ConfigTimedPermission::validDurations(sessionMs,saveMs)){ return false; }
		reset(); return gesture_.configure(spec) && permit_.configure(sessionMs,saveMs);
	}
	void reset(){ gesture_.reset(); permit_.reset(); usb_=mode_=0; }
	void interruptGesture(){ gesture_.reset(); }
	// rawとstableは同じローカル走査の生入力と安定状態とする。遠隔入力や論理イベントを渡さない。
	bool sample(const ConfigPermissionContext& c,std::uint32_t raw,std::uint32_t stable,std::uint32_t now){
		if(!context(c) || !valid()){ return false; }
		permit_.poll(c,now);
		return gesture_.sample(c.usb,true,raw,stable,now) && permit_.physicalGesture(c,now);
	}
	// 対象別RAM承認では既存セッションの期限を延長せず、ジェスチャー成立だけを通知する。
	bool sampleOperation(const ConfigPermissionContext& c,std::uint32_t raw,std::uint32_t stable,std::uint32_t now){
		return context(c) && valid() && permit_.poll(c,now) && gesture_.sample(c.usb,true,raw,stable,now);
	}
	bool poll(const ConfigPermissionContext& c,std::uint32_t now){ return context(c) && permit_.poll(c,now); }
	bool requestSave(const ConfigPermissionContext& c,std::uint32_t now,std::uint64_t target){
		if(!context(c) || !permit_.requestSave(c,now,target)){ return false; }
		gesture_.reset(); return true;
	}
	bool claimSave(const ConfigPermissionContext& c,std::uint32_t now,std::uint64_t target){ return context(c) && permit_.claimSave(c,now,target); }
	bool allowsSave(const ConfigPermissionContext& c,std::uint32_t now,std::uint64_t target){ return context(c) && permit_.allowsSave(c,now,target); }
	void finishSave(){ permit_.finishSave(); gesture_.reset(); }
	ConfigSaveApproval saveState() const{ return permit_.saveState(); }
	std::uint32_t remaining(std::uint32_t now) const{ return permit_.remaining(now); }
	std::uint32_t saveRemaining(std::uint32_t now) const{ return permit_.saveRemaining(now); }
};
}
