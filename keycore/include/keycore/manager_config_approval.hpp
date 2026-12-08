#pragma once
#include <keycore/config_approval_settings.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// TLS検証済み接続の内部サービス。設定値は予約時に固定し、旧HIDやBasicへ公開しない。
// 現段階ではRAM適用のみ。保護ストアへの確定保存は別の操作とする。
class ManagerConfigApproval {
	ConfigApprovalSettings& settings_;
	ManagerWriteCoordinator& coordinator_;
	ManagerWriteTarget pending_{};
	ConfigApprovalPolicy candidate_{};
	bool same(std::uint64_t channel,std::uint64_t target,ManagerTransport transport) const{ return channel && target && pending_.channel==channel && pending_.target==target && transport==ManagerTransport::VerifiedHttps; }
	void clear(){ pending_={}; candidate_={}; }
public:
	ManagerConfigApproval(ConfigApprovalSettings& settings,ManagerWriteCoordinator& coordinator):settings_(settings),coordinator_(coordinator){}
	ManagerConfigApproval(const ManagerConfigApproval&)=delete;
	ManagerConfigApproval& operator=(const ManagerConfigApproval&)=delete;
	void cancel(){ if(pending_.target){ coordinator_.cancelReservation(pending_); } clear(); }
	void poll(std::uint32_t now){ if(pending_.target && !coordinator_.reservationValid(pending_,now)){ cancel(); } }
	void channelClosed(std::uint64_t channel){ if(pending_.channel==channel){ cancel(); } coordinator_.channelClosed(channel); }
	std::uint64_t prepare(std::uint64_t channel,ManagerTransport transport,const ConfigApprovalPolicy& policy,std::uint32_t now){
		poll(now);
		if(pending_.target || !channel || transport!=ManagerTransport::VerifiedHttps || !coordinator_.usesAccess(settings_.access_) || !settings_.accepts(policy)){ return 0; }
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
		const auto id=coordinator_.beginWrite(pending_,transport,now);
		if(!id){ cancel(); return false; }
		clear();
		const bool applied=coordinator_.canContinue(id,now) && settings_.accepts(next) && settings_.apply_(next);
		if(applied){ settings_.policy_=next; }
		const bool finished=coordinator_.finishWrite(id);
		// 既存の所有者・管理モード・物理承認の世代を使い回さない。
		if(applied){ settings_.access_.stop(); }
		return finished && applied;
	}
};
}
