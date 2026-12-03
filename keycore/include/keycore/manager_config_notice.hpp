#pragma once
#include <keycore/config_notice.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 検証済みSecure通信の内部サービス。共有Coordinatorを用いる。現在はRAM適用のみ。
// 確定要求は同じ接続・予約・所有者再認証・明示確認を要求する。Flash保存は別の保護設定ストアが担当する。
class ManagerConfigNotice {
	ConfigNoticeSettings& settings_;
	ManagerWriteCoordinator& coordinator_;
	ManagerWriteTarget pending_{};
	ConfigNoticePolicy candidate_{};
	bool same(std::uint64_t channel,std::uint64_t target,ManagerTransport transport) const{ return channel && target && pending_.channel==channel && pending_.target==target && transport==ManagerTransport::VerifiedHttps; }
	void clear(){ pending_={}; candidate_={}; }
public:
	ManagerConfigNotice(ConfigNoticeSettings& settings,ManagerWriteCoordinator& coordinator):settings_(settings),coordinator_(coordinator){}
	ManagerConfigNotice(const ManagerConfigNotice&)=delete;
	ManagerConfigNotice& operator=(const ManagerConfigNotice&)=delete;
	void cancel(){ if(pending_.target){ coordinator_.cancelReservation(pending_); } clear(); }
	void poll(std::uint32_t now){ if(pending_.target && !coordinator_.reservationValid(pending_,now)){ cancel(); } }
	void channelClosed(std::uint64_t channel){ if(channel && pending_.channel==channel){ cancel(); } coordinator_.channelClosed(channel); }
	std::uint64_t prepare(std::uint64_t channel,ManagerTransport transport,const ConfigNoticePolicy& policy,std::uint32_t now){
		poll(now);
		if(pending_.target || !channel || transport!=ManagerTransport::VerifiedHttps || !policy.valid()){ return 0; }
		if(!coordinator_.reserveNew(ManagerWriteKind::ProtectedSetting,channel,transport,now,pending_)){ return 0; }
		candidate_=policy; return pending_.target;
	}
	std::uint32_t beginReauth(std::uint64_t channel,std::uint64_t target,ManagerTransport transport,std::uint32_t now){
		poll(now); if(!same(channel,target,transport)){ return 0; }
		return coordinator_.beginReauth(pending_,now);
	}
	bool commit(std::uint64_t channel,std::uint64_t target,ManagerTransport transport,std::uint32_t now,bool confirmed,bool idle){
		poll(now); if(!same(channel,target,transport)){ return false; }
		if(!confirmed || !idle){ cancel(); return false; }
		const auto next=candidate_;
		const auto id=coordinator_.beginWrite(pending_,transport,now); clear();
		if(!id){ return false; }
		const bool allowed=coordinator_.canContinue(id,now);
		if(allowed){ settings_.policy_=next; }
		return coordinator_.finishWrite(id) && allowed;
	}
};
}
