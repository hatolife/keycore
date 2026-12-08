#pragma once
#include "manager_client_registry_store.hpp"
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 登録・失効だけを対象とする固定長の予約内容。対象は再認証開始前に固定する。
struct ManagerClientOwnerRequest {
	ManagerWriteKind kind=ManagerWriteKind::RegisterClient;
	ManagerClientFingerprint fingerprint{};
	ManagerClientResource resource=ManagerClientResource::OtpCode;
	std::uint64_t record=0,client=0;
	bool valid() const{
		const bool present=std::any_of(fingerprint.begin(),fingerprint.end(),[](std::uint8_t b){ return b!=0; });
		if(kind==ManagerWriteKind::RegisterClient){ return present && !client && ManagerClientScope{1,record,1,resource}.valid(); }
		return kind==ManagerWriteKind::RevokeClient && client && !record && !present && resource==ManagerClientResource::OtpCode;
	}
};
// 既存の所有者セッション・対象別再認証・共通書込み排他を使用する。製品HTTPへの公開は別途行う。
// LiveとLeaseは個体信頼済み通信と現在のManager解除世代の内部検査。単一実行文脈・非再入で使用する。
class ManagerClientOwnerReservation {
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerWriteCoordinator& coordinator_;
	ManagerHttpPeer peer_{}; ManagerWriteTarget target_{}; ManagerClientOwnerRequest request_{};
	std::uint32_t ownerId_=0; std::uint64_t lease_=0,fido_=0; bool busy_=false,revoked_=false;
	bool peerAllowed(const ManagerHttpPeer& p) const{ return coordinator_.usesAccess(access_) && p.channel && p.connection && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure; }
	bool same(const ManagerHttpPeer& p) const{ return peerAllowed(p) && p.channel==peer_.channel && p.generation==peer_.generation; }
	template<class Live,class Lease> bool current(std::uint32_t now,Live live,Lease lease){ return !revoked_ && target_.target && same(peer_) && ownerId_ && owner_.sessionId(peer_.channel,now)==ownerId_ && lease_ && lease(peer_.channel,now)==lease_ && fido_ && coordinator_.fidoGeneration()==fido_ && live(peer_.channel); }
	void clear(){ peer_={}; target_={}; request_={}; ownerId_=0; lease_=fido_=0; revoked_=false; }
public:
	ManagerClientOwnerReservation(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator):access_(access),owner_(owner),coordinator_(coordinator){}
	ManagerClientOwnerReservation(const ManagerClientOwnerReservation&)=delete;
	ManagerClientOwnerReservation& operator=(const ManagerClientOwnerReservation&)=delete;
	~ManagerClientOwnerReservation(){ cancel(); }
	void cancel(){ if(busy_){ revoked_=true; return; } if(target_.target){ coordinator_.cancelReservation(target_); } clear(); }
	void channelClosed(std::uint64_t channel){ if(channel && channel==peer_.channel){ cancel(); } }
	template<class Live,class Lease> void poll(std::uint32_t now,Live live,Lease lease){ if(!busy_ && target_.target && (!current(now,live,lease) || !coordinator_.reservationValid(target_,now))){ cancel(); } }
	template<class Live,class Lease> std::uint64_t prepare(const ManagerHttpPeer& p,const ManagerClientOwnerRequest& r,std::uint32_t now,Live live,Lease lease){
		if(busy_){ return 0; } poll(now,live,lease);
		if(target_.target || !peerAllowed(p) || !r.valid() || !live(p.channel)){ return 0; }
		const auto session=owner_.sessionId(p.channel,now); const auto unlocked=lease(p.channel,now); const auto fido=coordinator_.fidoGeneration();
		if(!session || !unlocked || !fido || !coordinator_.reserveNew(r.kind,p.channel,p.transport,now,target_)){ return 0; }
		peer_=p; ownerId_=session; lease_=unlocked; fido_=fido; request_=r; return target_.target;
	}
	template<class Live,class Lease> std::uint32_t beginReauth(const ManagerHttpPeer& p,std::uint64_t id,std::uint32_t now,Live live,Lease lease){
		poll(now,live,lease); if(busy_ || !id || id!=target_.target || !same(p)){ return 0; } return coordinator_.beginReauth(target_,now);
	}
	// 確定後に失効した場合も記録は巻き戻さず、結果不明として返す。外側は応答配送の生存を再確認する。
	template<class Store,class Clock,class Live,class Lease> OwnerLogWrite execute(const ManagerHttpPeer& p,std::uint64_t id,Store& store,Clock clock,Live live,Lease lease){
		using W=OwnerLogWrite;
		if(busy_){ return W::Denied; } poll(clock(),live,lease);
		if(!id || id!=target_.target || !same(p)){ return W::Denied; }
		const auto ticket=coordinator_.beginWrite(target_,p.transport,clock()); if(!ticket){ cancel(); return W::Denied; }
		busy_=true;
		const auto guard=[&](){ const auto now=clock(); return current(now,live,lease) && coordinator_.canContinue(ticket,now); };
		auto result=W::Denied;
		if(guard()){
			if(request_.kind==ManagerWriteKind::RegisterClient){ result=store.add(request_.fingerprint,request_.resource,request_.record,guard); }
			else{ result=store.revoke(request_.client,guard); }
		}
		const bool currentAfter=guard(); const bool finished=coordinator_.finishWrite(ticket); busy_=false; clear();
		if(result==W::Saved && (!currentAfter || !finished)){ return W::Uncertain; }
		return result;
	}
};
}
