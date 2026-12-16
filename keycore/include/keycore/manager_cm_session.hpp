#pragma once
#include <keycore/manager_passkeys.hpp>
namespace keycore {
// Providerは標準CTAPのPIN/UV試行制限とcm権限を実際に検証し、独立した非公開のgrant番号を返す。
// authenticate(pin,size)は標準FIDOのpaut/ppautを使い回さない。grant()は失効時0、invalidate()は独立CM権限だけを消去する。
// 入力PINは借用のみ。呼出し元はTLS受信枠等のコピーを消去し、成功・失敗を含めログに残さない。
template<class Provider> class ManagerCmSession {
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerWriteCoordinator& coordinator_;
	Provider& provider_;
	ManagerHttpPeer peer_{};
	std::uint32_t session_=0,opened_=0,last_=0;
	std::uint64_t grant_=0,serial_=0,lease_=0,fido_=0;
	bool peerAllowed(const ManagerHttpPeer& p) const{ return owner_.usesAccess(access_) && coordinator_.usesOwner(access_,owner_) && p.usbManagement && p.channel && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure; }
public:
	ManagerCmSession(ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,Provider& provider):access_(access),owner_(owner),coordinator_(coordinator),provider_(provider){}
	bool usesProvider(const Provider& provider) const{ return &provider_==&provider; }
	bool usesContext(const ManagerAccess& access,const ManagerOwnerSession& owner,const ManagerWriteCoordinator& coordinator,const Provider& provider) const{
		return &access_==&access && &owner_==&owner && &coordinator_==&coordinator && &provider_==&provider;
	}
	ManagerCmSession(const ManagerCmSession&)=delete;
	ManagerCmSession& operator=(const ManagerCmSession&)=delete;
	~ManagerCmSession(){ invalidate(); }
	void invalidate(){ provider_.invalidate(); peer_={}; session_=opened_=last_=0; grant_=lease_=fido_=0; }
	void channelClosed(std::uint64_t channel){ if(channel && channel==peer_.channel){ invalidate(); } }
	void poll(std::uint32_t now){
		if(!lease_){ return; }
		if(!fido_ || fido_!=coordinator_.fidoGeneration() || !peerAllowed(peer_) || owner_.sessionId(peer_.channel,now)!=session_ || now-last_>=0x80000000u || now-opened_>=120000u || provider_.grant()!=grant_){ invalidate(); return; }
		last_=now;
	}
	// 所有者認証とは別に実CTAPのCM権限を取得する。標準CTAP・Flash処理と共通排他に入る。
	template<class Clock> bool authenticate(const ManagerHttpPeer& p,const std::uint8_t* pin,std::size_t size,Clock now){
		const auto started=now(); poll(started);
		if(!peerAllowed(p) || !pin || !size || size>63 || serial_==UINT64_MAX || !owner_.admit(p.channel,ManagerOperation::ReadPasskeys,0,false,started)){ return false; }
		const auto session=owner_.sessionId(p.channel,started); const auto fido=coordinator_.fidoGeneration();
		if(!fido){ return false; }
		if(!session){ return false; }
		const auto lock=coordinator_.beginRead(started); if(!lock){ return false; }
		invalidate();
		const bool ok=provider_.authenticate(pin,size);
		const auto grant=provider_.grant(); const auto finished=now();
		const bool released=coordinator_.finishRead(lock);
		if(!ok || !grant || !released || fido!=coordinator_.fidoGeneration() || finished-started>=120000u || !peerAllowed(p) || owner_.sessionId(p.channel,finished)!=session){ invalidate(); return false; }
		peer_=p; session_=session; opened_=last_=finished; grant_=grant; fido_=fido; lease_=++serial_; return true;
	}
	std::uint64_t lease(const ManagerHttpPeer& p,std::uint32_t session,std::uint32_t now){
		poll(now);
		if(!peerAllowed(p) || p.channel!=peer_.channel || p.generation!=peer_.generation || !session || session!=session_){ return 0; }
		return lease_;
	}
	// Providerの検証コールバック中は破壊的な失効処理をせず、生存性だけを検査する。
	bool stillAuthorized(std::uint32_t session,std::uint64_t grant,std::uint32_t now){
		return lease_ && fido_ && fido_==coordinator_.fidoGeneration() && session && session==session_ && grant && grant==grant_ && peerAllowed(peer_) && owner_.sessionId(peer_.channel,now)==session_ && now-last_<0x80000000u && now-opened_<120000u && provider_.grant()==grant_;
	}
	// 論理チャネルと内部発行の認可番号を固定。Providerのgrant値が再利用されても別の認可に移らない。
	bool stillAuthorizedLease(const ManagerHttpPeer& p,std::uint32_t session,std::uint64_t lease,std::uint64_t grant,std::uint32_t now){
		return lease && lease_==lease && p.connection &&
			p.channel==peer_.channel && peerAllowed(p) && stillAuthorized(session,grant,now);
	}
	// Backend内部では外部からgrantを受け取らず、同じ所有者セッションの有効なCM権限だけを取得する。
	std::uint64_t grantFor(std::uint32_t session,std::uint32_t now){ poll(now); if(!session || session!=session_){ return 0; } return grant_; }
};
}
