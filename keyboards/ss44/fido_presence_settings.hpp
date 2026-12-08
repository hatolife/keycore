#pragma once
#include "fido_presence_record.hpp"
#include <keycore/manager_access.hpp>
namespace ss44 {
enum class FidoPresenceStorage : std::uint8_t { RamEvaluation, Protected };
class ManagerFidoPresence;
class FidoPresenceSettings {
	keycore::ManagerAccess& access_;
	FidoPresenceConfig policy_{};
	const FidoPresenceStorage storage_;
	bool fault_=false,bootAttempted_=false,bootReady_=false;
	bool (*const apply_)(const FidoPresenceConfig&);
	bool (*const accepts_)(const FidoPresenceConfig&);
	friend class ManagerFidoPresence;
public:
	FidoPresenceSettings(keycore::ManagerAccess& access,bool (*apply)(const FidoPresenceConfig&),bool (*accepts)(const FidoPresenceConfig&),FidoPresenceStorage storage=FidoPresenceStorage::RamEvaluation):access_(access),storage_(storage),apply_(apply),accepts_(accepts){}
	FidoPresenceSettings(const FidoPresenceSettings&)=delete;
	FidoPresenceSettings& operator=(const FidoPresenceSettings&)=delete;
	FidoPresenceConfig policy() const{ return policy_; }
	bool faulted() const{ return fault_; }
	bool protectedStorage() const{ return storage_==FidoPresenceStorage::Protected; }
	bool ready() const{ return !fault_ && (storage_==FidoPresenceStorage::RamEvaluation || (protectedStorage() && bootReady_)); }
	bool accepts(const FidoPresenceConfig& p) const{ return ready() && p.valid(0) && apply_ && accepts_ && accepts_(p); }
	// 起動専用。開始時に承認を停止し、真正な記録の読戻しとボード構成が成功した場合だけ解除する。
	// configureは通常のSecure変更とは別の信頼済み起動ポート。guardは起動区間と入出力停止を検査する。
	template<class Store,class Guard,class Configure,class Stop> bool restoreAtBoot(Store& store,std::uint32_t settingKeys,Guard guard,Configure configure,Stop stop){
		if(!protectedStorage() || bootAttempted_){ return false; }
		bootAttempted_=true; stop();
		const auto permitted=[&](){ return access_.mode()==keycore::ManagerMode::Restricted && guard(); };
		FidoPresenceConfig next;
		if(permitted() && store.load(next,settingKeys,permitted) && next.valid(settingKeys) && apply_ && accepts_ && accepts_(next) && permitted() && configure(next) && permitted()){
			policy_=next; bootReady_=true; return true;
		}
		fault_=true; access_.stop(); stop(); return false;
	}
};
// Secure接続と共有Coordinatorが実装された構成だけで変更サービスに接続する。
FidoPresenceSettings& fidoPresenceSettings();
}
