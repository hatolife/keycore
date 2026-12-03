#pragma once
#include <keycore/config_gesture.hpp>
#include <keycore/config_timed_permission.hpp>
#include <keycore/manager_access.hpp>
namespace keycore {
// 時間制限付きローカル承認の保護設定。他の入力源・許可方式とは別に検証する。
struct ConfigApprovalPolicy {
	ConfigGestureSpec gesture{};
	std::uint32_t waitMs=30000u,sessionMs=300000u,saveMs=30000u;
	bool valid(std::uint32_t allowed) const{
		return ConfigGesture::validSpec(gesture,allowed) && ConfigTimedPermission::validDurations(sessionMs,saveMs) && waitMs>=1000u && waitMs<=30000u && waitMs>gesture.holdMs+100u && saveMs>gesture.holdMs+100u;
	}
};
class ManagerConfigApproval;
class ConfigApprovalSettings {
	ManagerAccess& access_;
	ConfigApprovalPolicy policy_;
	const std::uint32_t allowed_;
	bool (*const apply_)(const ConfigApprovalPolicy&);
	friend class ManagerConfigApproval;
public:
	ConfigApprovalSettings(ManagerAccess& access,ConfigApprovalPolicy policy,std::uint32_t allowed,bool (*apply)(const ConfigApprovalPolicy&)):access_(access),policy_(policy),allowed_(allowed),apply_(apply){}
	ConfigApprovalSettings(const ConfigApprovalSettings&)=delete;
	ConfigApprovalSettings& operator=(const ConfigApprovalSettings&)=delete;
	ConfigApprovalPolicy policy() const{ return policy_; }
	bool accepts(const ConfigApprovalPolicy& p) const{ return apply_ && p.valid(allowed_); }
};
}
