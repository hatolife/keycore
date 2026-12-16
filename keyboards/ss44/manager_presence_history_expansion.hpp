#pragma once
#include "manager_protected_presence.hpp"
#include <history_resize_confirmation.hpp>
namespace ss44 {
// Secure外側タスク専用の予約集合拡大。通常の方針編集・未認証の設定HIDから呼ばない。
// 履歴自体は書き換えない。全項目が共存可能な場合だけ、真正な方針を切り替え、再起動を要求する。
template<class Store,class Port> template<class History>
class ManagerProtectedPresence<Store,Port>::Expansion {
	using Transport=keycore::ManagerTransport;
	ManagerProtectedPresence& parent_;
	History& history_;
	const std::uint64_t device_;
	keycore::ManagerWriteTarget request_{};
	keycore::HistoryResizeContext context_{};
	FidoPresenceConfig next_{};
	std::uint32_t keys_=0;
	std::uint64_t reservation_=0;
	bool connected(std::uint32_t now){
		return parent_.idle(now) && parent_.port_.settingKeys()==keys_ &&
			parent_.owner_.sessionId(request_.channel,now)==context_.session &&
			parent_.port_.supportsAfterRestart(next_) && next_.valid(keys_);
	}
	bool pending(){
		const auto now=parent_.clock();
		return request_.target && connected(now) && parent_.coordinator_.reservationValid(request_,now);
	}
	void reset(){ request_={}; context_={}; next_={}; reservation_=0; keys_=0; }
public:
	Expansion(ManagerProtectedPresence& binding,History& history,std::uint64_t device):parent_(binding),history_(history),device_(device){}
	Expansion(const Expansion&)=delete;
	Expansion& operator=(const Expansion&)=delete;
	~Expansion(){ cancel(); }
	void cancel(){
		if(!request_.target){ return; }
		history_.cancelExpansion(reservation_); parent_.coordinator_.cancelReservation(request_); reset();
	}
	void poll(){ if(request_.target && !pending()){ cancel(); } }
	std::uint64_t prepare(std::uint64_t channel,Transport transport,const FidoPresenceConfig& policy,std::uint32_t revision){
		poll();
		const auto now=parent_.clock();
		if(request_.target || !device_ || !channel || !revision || transport!=Transport::VerifiedHttps || !parent_.idle(now)){ return 0; }
		const auto session=parent_.owner_.sessionId(channel,now);
		if(!session || !parent_.coordinator_.reservePresenceExpansion(channel,transport,now,request_)){ return 0; }
		context_={device_,session,revision}; next_=policy; keys_=parent_.port_.settingKeys();
		const auto before=FidoCaptureMask|parent_.settings_.policy().mask();
		reservation_=history_.reserveExpansion(context_,before,FidoCaptureMask|next_.mask(),[&](){ return pending(); });
		if(!reservation_){ cancel(); return 0; }
		return request_.target;
	}
	std::uint32_t beginReauth(std::uint64_t channel,std::uint64_t target){
		poll(); if(!target || request_.channel!=channel || request_.target!=target){ return 0; }
		return parent_.coordinator_.beginReauth(request_,parent_.clock());
	}
	// 通信の明示確認と応答完了後。成功は方針の保存のみで、新しい承認方式が稼働中という意味ではない。
	bool commit(std::uint64_t channel,std::uint64_t target,Transport transport,bool confirmed){
		poll(); if(!target || request_.channel!=channel || request_.target!=target){ return false; }
		if(!confirmed || transport!=Transport::VerifiedHttps){ cancel(); return false; }
		auto& coordinator=parent_.coordinator_;
		const auto write=coordinator.beginWrite(request_,transport,parent_.clock());
		if(!write){ cancel(); return false; }
		const auto guard=[&](){ const auto now=parent_.clock(); return connected(now) && coordinator.canContinue(write,now); };
		const bool retired=history_.retireForExpansion(context_,reservation_,FidoCaptureMask|next_.mask(),guard);
		bool saved=false;
		if(retired){
			const auto result=parent_.store_.replace(parent_.settings_.policy(),next_,keys_,guard);
			saved=result==decltype(result)::Saved && guard();
		}
		const bool finished=coordinator.finishWrite(write); reset();
		if(retired){
			parent_.retired_=true; parent_.access_.stop(); parent_.port_.stopPresence();
		}
		return saved && finished;
	}
};
}
