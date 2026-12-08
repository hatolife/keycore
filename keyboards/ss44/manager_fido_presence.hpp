#pragma once
#include "fido_presence_settings.hpp"
#include <keycore/manager_write_coordinator.hpp>
namespace ss44 {
// 本体の検証済みSecure通信からだけ使用する。共通Coordinatorによる所有者再認証・対象拘束・排他を必須とする。
class ManagerFidoPresence {
	FidoPresenceSettings& settings_;
	keycore::ManagerWriteCoordinator& coordinator_;
	keycore::ManagerWriteTarget pending_{};
	FidoPresenceConfig candidate_{};
	bool same(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport) const{ return channel && target && pending_.channel==channel && pending_.target==target && transport==keycore::ManagerTransport::VerifiedHttps; }
	void clear(){ pending_={}; candidate_={}; }
public:
	ManagerFidoPresence(FidoPresenceSettings& settings,keycore::ManagerWriteCoordinator& coordinator):settings_(settings),coordinator_(coordinator){}
	ManagerFidoPresence(const ManagerFidoPresence&)=delete;
	ManagerFidoPresence& operator=(const ManagerFidoPresence&)=delete;
	void cancel(){ if(pending_.target){ coordinator_.cancelReservation(pending_); } clear(); }
	void poll(std::uint32_t now){ if(pending_.target && !coordinator_.reservationValid(pending_,now)){ cancel(); } }
	void channelClosed(std::uint64_t channel){ if(channel && pending_.channel==channel){ cancel(); } coordinator_.channelClosed(channel); }
	std::uint64_t prepare(std::uint64_t channel,keycore::ManagerTransport transport,const FidoPresenceConfig& policy,std::uint32_t now){
		poll(now);
		if(pending_.target || !channel || transport!=keycore::ManagerTransport::VerifiedHttps || !coordinator_.usesAccess(settings_.access_) || !settings_.accepts(policy)){ return 0; }
		if(!coordinator_.reserveNew(keycore::ManagerWriteKind::ProtectedSetting,channel,transport,now,pending_)){ return 0; }
		candidate_=policy; return pending_.target;
	}
	// 通信・保護保存形式の候補を予約時に検証する。現在の設定承認キーとの競合もprepareで再検査する。
	std::uint64_t prepareRecord(std::uint64_t channel,keycore::ManagerTransport transport,const std::uint8_t* data,std::size_t size,std::uint32_t now){
		FidoPresenceConfig next;
		if(!decodeFidoPresence(next,data,size,0)){ return 0; }
		return prepare(channel,transport,next,now);
	}
	std::uint32_t beginReauth(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport,std::uint32_t now){
		poll(now); if(!same(channel,target,transport)){ return 0; }
		return coordinator_.beginReauth(pending_,now);
	}
	// RAM適用のみ。永続化は信頼済み保護設定ストアの接続後に行う。
	bool commit(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport,std::uint32_t now,bool confirmed,bool idle){
		poll(now); if(!same(channel,target,transport)){ return false; }
		if(!confirmed || !idle){ cancel(); return false; }
		const auto next=candidate_;
		const auto id=coordinator_.beginWrite(pending_,transport,now);
		if(!id){ cancel(); return false; }
		clear();
		const bool applied=coordinator_.canContinue(id,now) && settings_.accepts(next) && settings_.apply_(next);
		if(applied){ settings_.policy_=next; }
		const bool finished=coordinator_.finishWrite(id);
		if(applied){ settings_.access_.stop(); }
		return applied && finished;
	}
};
}
