#pragma once
#include "record.hpp"
#include "../secret/secret_buffer.hpp"
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_write_coordinator.hpp>
#include <algorithm>
namespace keycore {
// Secureの操作予約を既存の再認証・物理承認・共有排他へ接続する内部境界。
// Leaseは同じManagerSecretLifecycleの解除世代を返す。Executeは信頼済み内部処理のみとする。
struct OathManagerRequest {
	ManagerWriteKind kind=ManagerWriteKind::RegisterOtp;
	std::uint32_t generation=0;
	std::uint64_t id=0,utcMs=0;
	std::uint32_t uncertaintyMs=0;
	bool copy=false;
	unsigned layer=0,key=0;
	OathRecordPolicy policy{}; bool confirmed=false;
};
template<class Lifecycle> class OathManagerReservation {
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerWriteCoordinator& coordinator_; Lifecycle& lifecycle_;
	ManagerHttpPeer peer_{}; ManagerWriteTarget target_{}; OathManagerRequest request_{};
	SecretBuffer<OathRecordBytes> record_;
	std::uint32_t session_=0; std::uint64_t lease_=0,fido_=0; bool busy_=false,revoked_=false;
	bool peer(const ManagerHttpPeer& p) const{ return owner_.usesAccess(access_) && coordinator_.usesOwner(access_,owner_) && lifecycle_.usesOwner(access_,owner_) && p.usbManagement && p.channel && p.connection && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure; }
	bool same(const ManagerHttpPeer& p) const{ return peer(p) && p.channel==peer_.channel && p.generation==peer_.generation; }
	bool live(std::uint32_t now){ return !revoked_ && target_.target && same(peer_) && session_ && owner_.sessionId(peer_.channel,now)==session_ && lease_ && lifecycle_.managerLease(peer_.channel,now)==lease_ && fido_ && coordinator_.fidoGeneration()==fido_; }
	void clear(){ record_.clear(); peer_={}; target_={}; request_={}; session_=0; lease_=fido_=0; revoked_=false; }
	static bool valid(const OathManagerRequest& r,const std::uint8_t* data,std::size_t n){
		if(r.kind!=ManagerWriteKind::SetOtpBinding && (r.layer || r.key)){ return false; }
		if(r.kind!=ManagerWriteKind::ChangeOtpPolicy && (r.confirmed || r.policy.enabled!=OathRecordPolicy::All || r.policy.fresh || r.policy.physical)){ return false; }
		if(r.kind==ManagerWriteKind::RegisterOtp){ OathRecordView v; return r.generation && !r.id && !r.utcMs && !r.uncertaintyMs && !r.copy && viewOathRecord(data,n,v) && oathSelected(v.kind); }
		if(n || data){ return false; }
		switch(r.kind){
		case ManagerWriteKind::UnlockOtpFeature: return !r.generation && !r.id && !r.utcMs && !r.uncertaintyMs && !r.copy;
		case ManagerWriteKind::SetOtpBinding: return r.generation && r.layer<32 && r.key<64 && !r.utcMs && !r.uncertaintyMs && !r.copy;
		case ManagerWriteKind::DeleteOtp: return r.generation && r.id && !r.utcMs && !r.uncertaintyMs && !r.copy;
		case ManagerWriteKind::SynchronizeOtpTime: return !r.generation && !r.id && r.uncertaintyMs<=5000 && r.utcMs<=UINT64_MAX-86400000 && !r.copy;
		case ManagerWriteKind::ChangeOtpPolicy: return r.generation && r.id && !r.utcMs && !r.uncertaintyMs && !r.copy && r.confirmed && r.policy.valid();
		case ManagerWriteKind::ReadOtpCodePhysicalFresh:
		case ManagerWriteKind::ReadOtpCodeFresh: return !r.generation && r.id && !r.utcMs && !r.uncertaintyMs;
		case ManagerWriteKind::AuthorizePhysicalOtpFresh:
		case ManagerWriteKind::RequestOtpHidFresh: return !r.generation && r.id && !r.utcMs && !r.uncertaintyMs && !r.copy;
		default: return false;
		}
	}
public:
	OathManagerReservation(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,Lifecycle& lifecycle):access_(access),owner_(owner),coordinator_(coordinator),lifecycle_(lifecycle){}
	OathManagerReservation(const OathManagerReservation&)=delete;
	OathManagerReservation& operator=(const OathManagerReservation&)=delete;
	~OathManagerReservation(){ cancel(); }
	void cancel(){ if(busy_){ revoked_=true; return; } if(target_.target){ coordinator_.cancelReservation(target_); } clear(); }
	void poll(std::uint32_t now){ if(!busy_ && target_.target && (!live(now) || !coordinator_.reservationValid(target_,now))){ cancel(); } }
	void channelClosed(std::uint64_t channel){ if(channel && channel==peer_.channel){ cancel(); } }
	bool validFor(const ManagerHttpPeer& p,std::uint64_t id,std::uint32_t now){ poll(now); return !busy_ && id && id==target_.target && same(p); }
	bool cancelFor(const ManagerHttpPeer& p,std::uint64_t id,std::uint32_t now){ if(!validFor(p,id,now)){ return false; } cancel(); return true; }
	// 本文を予約時に固定し、以後は予約番号だけで再認証と実行を要求する。
	std::uint64_t prepare(const ManagerHttpPeer& p,const OathManagerRequest& request,const std::uint8_t* data,std::size_t size,std::uint32_t now){
		if(busy_){ return 0; } poll(now);
		if(target_.target || !peer(p) || !valid(request,data,size)){ return 0; }
		const auto session=owner_.sessionId(p.channel,now); const auto lease=lifecycle_.managerLease(p.channel,now); const auto fido=coordinator_.fidoGeneration();
		if(!session || !lease || !fido || !coordinator_.reserveNew(request.kind,p.channel,p.transport,now,target_)){ return 0; }
		peer_=p; session_=session; lease_=lease; fido_=fido; request_=request;
		if(size){ std::copy_n(data,size,record_.data()); } return target_.target;
	}
	std::uint32_t beginReauth(const ManagerHttpPeer& p,std::uint64_t reservation,std::uint32_t now){
		poll(now); if(busy_ || !reservation || reservation!=target_.target || !same(p)){ return 0; } return coordinator_.beginReauth(target_,now);
	}
	// 同じ解除・接続・FIDO世代と予約を消費し、実行直前と各不可逆境界で生存を検査する。
	// 結果はコールバックの外で公開する。失効後は実行済み書込みを取り消さず、結果不明として扱う。
	template<class Clock,class Execute> bool execute(const ManagerHttpPeer& p,std::uint64_t reservation,Clock clock,Execute execute){
		if(busy_){ return false; } poll(clock());
		if(!reservation || reservation!=target_.target || !same(p)){ return false; }
		const auto ticket=coordinator_.beginWrite(target_,p.transport,clock()); if(!ticket){ cancel(); return false; }
		busy_=true;
		const auto guard=[&](){ const auto now=clock(); return live(now) && coordinator_.canContinue(ticket,now); };
		const bool ok=guard() && execute(static_cast<const OathManagerRequest&>(request_),static_cast<const SecretBuffer<OathRecordBytes>&>(record_),guard) && guard();
		const bool finished=coordinator_.finishWrite(ticket); busy_=false; clear(); return ok && finished;
	}
};
}
