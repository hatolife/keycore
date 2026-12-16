#pragma once
#include "manager_http_fido_presence.hpp"
#include "fido_presence_anchored_store.hpp"
namespace ss44 {
// 明示的なSecure構成用。実アンカー・専用MAC・製造時登録がない製品には取り付けない。
// 起動から再認証、保存、適用まで同一Store・所有者・排他を使用し、RAM評価には戻らない。
template<class Store,class Port> class ManagerProtectedPresence {
	using Policy=bool (*)(const FidoPresenceConfig&);
	Store& store_;
	Port& port_;
	keycore::ManagerAccess& access_;
	keycore::ManagerOwnerSession& owner_;
	keycore::ManagerWriteCoordinator& coordinator_;
	const bool bound_;
	bool retired_=false;
	FidoPresenceSettings settings_;
	ManagerFidoPresence service_;
	ManagerHttpFidoPresence<ManagerProtectedPresence> http_;
	friend class ManagerHttpFidoPresence<ManagerProtectedPresence>;
	bool secureReady(){ return bound_ && !retired_ && settings_.ready() && !store_.faulted() && port_.secureReady(); }
	bool idle(std::uint32_t now){ return secureReady() && port_.idle(now); }
	std::uint32_t clock(){ return port_.clock(); }
public:
	ManagerProtectedPresence(keycore::ManagerAccess& access,keycore::ManagerOwnerSession& owner,keycore::ManagerWriteCoordinator& coordinator,
		Store& store,Port& port,Policy apply,Policy accepts):
		store_(store),port_(port),access_(access),owner_(owner),coordinator_(coordinator),bound_(owner.usesAccess(access) && coordinator.usesOwner(access,owner)),
		settings_(access,apply,accepts,FidoPresenceStorage::Protected),service_(settings_,coordinator),http_(access,owner,service_,*this){}
	ManagerProtectedPresence(const ManagerProtectedPresence&)=delete;
	ManagerProtectedPresence& operator=(const ManagerProtectedPresence&)=delete;
	// 起動区間ではHTTPS接続を要求しない。入力停止、起動専用許可、設定キーの一致を復元前後に検証する。
	bool restoreAtBoot(){
		const auto keys=port_.settingKeys();
		return settings_.restoreAtBoot(store_,keys,
			[&](){ return bound_ && port_.bootPermitted() && port_.settingKeys()==keys; },
			[&](const FidoPresenceConfig& p){ return port_.configureAtBoot(p); },
			[&](){ port_.stopPresence(); });
	}
	// 履歴併用時は、真正な最新方針と全項目の読戻しを終えた履歴の固定予約集合を照合してから承認を開始する。
	template<class History> bool restoreWithHistoryAtBoot(const History& history){
		const auto keys=port_.settingKeys();
		return settings_.restoreAtBoot(store_,keys,
			[&](){ return bound_ && history.ready() && port_.bootPermitted() && port_.settingKeys()==keys; },
			[&](const FidoPresenceConfig& p){ return history.usesReservation(FidoCaptureMask|p.mask()) && port_.configureAtBoot(p); },
			[&](){ port_.stopPresence(); });
	}
	bool ready(){ return secureReady(); }
	keycore::ManagerHttpRoute route(){ return http_.route(); }
	// 応答配送後に外側タスクから呼ぶ。保存先や照合条件を要求側から差し替えられない。
	bool advance(){
		return http_.advanceProtected(store_,[&](){ return port_.settingKeys(); },[&](){ port_.stopPresence(); });
	}
	bool faulted() const{ return retired_ || settings_.faulted() || store_.faulted(); }
	template<class History> class Expansion;
};
}
