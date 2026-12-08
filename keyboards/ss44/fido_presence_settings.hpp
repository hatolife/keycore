#pragma once
#include "fido_presence_record.hpp"
#include <keycore/manager_access.hpp>
namespace ss44 {
class ManagerFidoPresence;
class FidoPresenceSettings {
	keycore::ManagerAccess& access_;
	FidoPresenceConfig policy_{};
	bool fault_=false;
	bool (*const apply_)(const FidoPresenceConfig&);
	bool (*const accepts_)(const FidoPresenceConfig&);
	friend class ManagerFidoPresence;
public:
	FidoPresenceSettings(keycore::ManagerAccess& access,bool (*apply)(const FidoPresenceConfig&),bool (*accepts)(const FidoPresenceConfig&)):access_(access),apply_(apply),accepts_(accepts){}
	FidoPresenceSettings(const FidoPresenceSettings&)=delete;
	FidoPresenceSettings& operator=(const FidoPresenceSettings&)=delete;
	FidoPresenceConfig policy() const{ return policy_; }
	bool faulted() const{ return fault_; }
	bool accepts(const FidoPresenceConfig& p) const{ return !fault_ && p.valid(0) && apply_ && accepts_ && accepts_(p); }
};
// Secure接続と共有Coordinatorが実装された構成だけで変更サービスに接続する。
FidoPresenceSettings& fidoPresenceSettings();
}
