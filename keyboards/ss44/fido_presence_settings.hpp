#pragma once
#include "fido_presence_policy.hpp"
#include <keycore/manager_access.hpp>
namespace ss44 {
// ボードが備えるローカル入力源だけを許可する。非準拠の自動承認・BOOTSELへの変更は別構成とする。
struct FidoPresenceConfig {
	keycore::PresencePolicy presence=FidoPolicy;
	FidoInputPolicy input=FidoInput;
	FidoNoticeStyle notice=FidoNotice;
	std::uint32_t mask() const{
		if(presence.mode==keycore::PresenceMode::Any){ return ConfigAllowedKeys; }
		return static_cast<std::uint32_t>(presence.keys);
	}
	bool valid(std::uint32_t settingKeys) const{
		using M=keycore::PresenceMode;
		if(!keycore::PhysicalPresence::valid(presence,ConfigAllowedKeys) || static_cast<unsigned>(input)>2 || static_cast<unsigned>(notice)>2){ return false; }
		if(presence.mode!=M::Any && presence.mode!=M::Key && presence.mode!=M::Hold && presence.mode!=M::Chord){ return false; }
		if(presence.mode!=M::Any && (mask()&(ConfigEntryKeys|settingKeys))){ return false; }
		if(input==FidoInputPolicy::SuppressOnSuccess){
			if(presence.mode!=M::Hold && presence.mode!=M::Chord){ return false; }
			const auto rest=mask()&(mask()-1u);
			if(rest && (rest&(rest-1u))){ return false; }
		}
		return true;
	}
};
class ManagerFidoPresence;
class FidoPresenceSettings {
	keycore::ManagerAccess& access_;
	FidoPresenceConfig policy_{};
	bool (*const apply_)(const FidoPresenceConfig&);
	bool (*const accepts_)(const FidoPresenceConfig&);
	friend class ManagerFidoPresence;
public:
	FidoPresenceSettings(keycore::ManagerAccess& access,bool (*apply)(const FidoPresenceConfig&),bool (*accepts)(const FidoPresenceConfig&)):access_(access),apply_(apply),accepts_(accepts){}
	FidoPresenceSettings(const FidoPresenceSettings&)=delete;
	FidoPresenceSettings& operator=(const FidoPresenceSettings&)=delete;
	FidoPresenceConfig policy() const{ return policy_; }
	bool accepts(const FidoPresenceConfig& p) const{ return apply_ && accepts_ && accepts_(p); }
};
// Secure接続と共有Coordinatorが実装された構成だけで変更サービスに接続する。
FidoPresenceSettings& fidoPresenceSettings();
}
