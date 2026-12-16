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
	std::uint64_t write_=0;
	bool same(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport) const{ return channel && target && pending_.channel==channel && pending_.target==target && transport==keycore::ManagerTransport::VerifiedHttps; }
	void clear(){ pending_={}; candidate_={}; write_=0; }
public:
	ManagerFidoPresence(FidoPresenceSettings& settings,keycore::ManagerWriteCoordinator& coordinator):settings_(settings),coordinator_(coordinator){}
	ManagerFidoPresence(const ManagerFidoPresence&)=delete;
	ManagerFidoPresence& operator=(const ManagerFidoPresence&)=delete;
	void cancel(){
		if(write_){ coordinator_.finishWrite(write_); }
		else if(pending_.target){ coordinator_.cancelReservation(pending_); }
		clear();
	}
	void poll(std::uint32_t now){
		if(write_){ if(!coordinator_.canContinue(write_,now)){ cancel(); } }
		else if(pending_.target && !coordinator_.reservationValid(pending_,now)){ cancel(); }
	}
	bool usesAccess(const keycore::ManagerAccess& access) const{ return &settings_.access_==&access && coordinator_.usesAccess(access); }
	bool usesOwner(const keycore::ManagerAccess& access,const keycore::ManagerOwnerSession& owner) const{
		return &settings_.access_==&access && owner.usesAccess(access) && coordinator_.usesOwner(access,owner);
	}
	bool readRecord(FidoPresenceRecord& out) const{ return settings_.ready() && encodeFidoPresence(out,settings_.policy(),0); }
	bool validFor(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport,std::uint32_t now){ poll(now); return same(channel,target,transport); }
	bool cancelFor(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport,std::uint32_t now){
		if(!validFor(channel,target,transport,now)){ return false; }
		cancel(); return true;
	}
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
		poll(now); if(write_ || !same(channel,target,transport)){ return 0; }
		return coordinator_.beginReauth(pending_,now);
	}
	// 再認証を消費し、確定受付の配送中もFIDO・他の書込みとの排他を維持する。
	bool queueCommit(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport,std::uint32_t now,bool confirmed,bool idle){
		poll(now); if(write_ || !same(channel,target,transport)){ return false; }
		if(!confirmed || !idle || !settings_.accepts(candidate_)){ cancel(); return false; }
		write_=coordinator_.beginWrite(pending_,transport,now);
		if(!write_){ cancel(); return false; }
		return true;
	}
	bool queuedFor(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport,std::uint32_t now){ return validFor(channel,target,transport,now) && write_; }
	// RAM適用のみ。通信配送後の外側タスクから呼び、保存成功とはみなさない。
	bool advanceCommit(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport,std::uint32_t now,bool idle){
		if(!queuedFor(channel,target,transport,now)){ return false; }
		if(settings_.protectedStorage()){ cancel(); return false; }
		const auto next=candidate_;
		const bool applied=idle && settings_.accepts(next) && coordinator_.canContinue(write_,now) && settings_.apply_(next);
		if(applied){ settings_.policy_=next; }
		const bool finished=coordinator_.finishWrite(write_); clear();
		if(applied){ settings_.access_.stop(); }
		return applied && finished;
	}
	// 保護Storeとの評価接続。確定後にRAM適用不能・確定結果不明なら認証入力源を停止し、再起動時の真正な復元を要求する。
	// clock/idle/settingKeysは信頼済み外側タスクの最新証拠、stopは物理承認の停止を保証する非再入処理とする。
	template<class Store,class Clock,class Idle,class Keys,class Stop> bool advanceProtectedCommit(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport,Store& store,Clock clock,Idle idle,Keys settingKeys,Stop stop){
		if(!queuedFor(channel,target,transport,clock())){ return false; }
		if(!settings_.protectedStorage()){ cancel(); return false; }
		const auto before=settings_.policy_,next=candidate_;
		const auto keys=settingKeys();
		const auto guard=[&](){ const auto now=clock(); return coordinator_.canContinue(write_,now) && idle(now) && settingKeys()==keys && settings_.accepts(next); };
		if(!guard()){ cancel(); return false; }
		const auto result=store.replace(before,next,keys,guard);
		using W=decltype(store.replace(before,next,keys,guard));
		bool applied=false,fault=false;
		if(result==W::Saved){
			applied=guard() && settings_.apply_(next);
			if(applied){ settings_.policy_=next; }else{ fault=true; }
		}else if(result!=W::Denied){
			FidoPresenceConfig current; FidoPresenceRecord actual{},expected{};
			fault=result==W::Uncertain || !store.load(current,keys,guard) || !encodeFidoPresence(actual,current,keys) || !encodeFidoPresence(expected,before,keys) || actual!=expected;
		}
		const bool finished=coordinator_.finishWrite(write_); clear();
		if(fault || !finished){ settings_.fault_=true; settings_.access_.stop(); stop(); return false; }
		if(applied){ settings_.access_.stop(); }
		return applied;
	}
	bool commit(std::uint64_t channel,std::uint64_t target,keycore::ManagerTransport transport,std::uint32_t now,bool confirmed,bool idle){
		return queueCommit(channel,target,transport,now,confirmed,idle) && advanceCommit(channel,target,transport,now,idle);
	}
};
}
