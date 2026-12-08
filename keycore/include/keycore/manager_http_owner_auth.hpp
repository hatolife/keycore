#pragma once
#include <keycore/manager_http_router.hpp>
#include <keycore/manager_owner_auth.hpp>
namespace keycore {
// 検証済みHTTPS専用。Providerは現在の接続確認、永続試行制限を含む内部認証、秘密寿命を含む切断処理を提供する。
// パスフレーズは受信枠から同期借用するだけで保持しない。試行番号は認証証拠ではない。
template<class Provider> class ManagerHttpOwnerAuth {
	using S=ManagerHttpStatus;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	Provider& provider_;
	ManagerHttpPeer response_{};
	std::uint32_t attempt_=0,session_=0;
	enum class Reply : std::uint8_t { None, Challenge, Authenticated, Closed };
	Reply reply_=Reply::None;
	bool allowed(const ManagerHttpPeer& p) const{ return p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps && access_.admit(ManagerOperation::OwnerAuthenticate,{p.transport,false,false,false,false,p.generation}) && provider_.connected(p); }
	bool same(const ManagerHttpPeer& p) const{ return p.connection==response_.connection && p.channel==response_.channel && p.generation==response_.generation && p.transport==response_.transport && p.usbManagement==response_.usbManagement; }
	void clear(){ response_={}; attempt_=session_=0; reply_=Reply::None; }
	void retire(std::uint64_t channel){ provider_.channelClosed(channel); owner_.channelClosed(channel); }
	static std::uint32_t readId(const char* p){ std::uint32_t id=0; for(unsigned i=0;i<4;++i){ id|=std::uint32_t(static_cast<unsigned char>(p[i]))<<(8*i); } return id; }
	static void writeId(std::uint8_t* p,std::uint32_t id){ for(unsigned i=0;i<4;++i){ p[i]=static_cast<std::uint8_t>(id>>(8*i)); } }
public:
	ManagerHttpOwnerAuth(ManagerAccess& access,ManagerOwnerSession& owner,Provider& provider):access_(access),owner_(owner),provider_(provider){}
	ManagerHttpOwnerAuth(const ManagerHttpOwnerAuth&)=delete;
	ManagerHttpOwnerAuth& operator=(const ManagerHttpOwnerAuth&)=delete;
	static bool matches(const ManagerHttpRequest& req){ return req.post && (req.path.equals("/api/v1/owner-login-begin") || req.path.equals("/api/v1/owner-authenticate") || req.path.equals("/api/v1/owner-logout")); }
	S dispatch(const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t capacity,std::size_t& written){
		written=0;
		if(!matches(req)){ return S::NotFound; }
		if(!allowed(peer)){ return S::Denied; }
		if(response_.connection){ return S::Busy; }
		if(req.path.equals("/api/v1/owner-login-begin")){
			if(req.body.size || !out || capacity<4){ return S::Invalid; }
			if(owner_.authenticated(peer.channel,now)){ return S::Conflict; }
			const auto id=owner_.beginLogin(peer.channel,peer.transport,now); if(!id){ return S::Denied; }
			response_=peer; attempt_=id; reply_=Reply::Challenge; writeId(out,id); written=4; return S::Ok;
		}
		if(req.path.equals("/api/v1/owner-logout")){
			if(req.body.size){ return S::Invalid; }
			retire(peer.channel); response_=peer; reply_=Reply::Closed; return S::Ok;
		}
		if(!req.body.data || req.body.size<5 || req.body.size>132){ return S::Invalid; }
		const auto id=readId(req.body.data);
		if(!owner_.pendingAttempt(peer.channel,id,now)){ return S::Denied; }
		const auto result=provider_.authenticate(peer,id,reinterpret_cast<const std::uint8_t*>(req.body.data+4),req.body.size-4);
		if(result==ManagerAttemptResult::Busy){ return S::Busy; }
		if(result!=ManagerAttemptResult::Accepted){ return S::Denied; }
		now=provider_.clock(); const auto session=owner_.sessionId(peer.channel,now);
		if(!allowed(peer) || !session || owner_.pendingAttempt(peer.channel,id,now) || !owner_.authenticationResponseValid(peer.channel,id,now)){ retire(peer.channel); return S::Denied; }
		response_=peer; attempt_=id; session_=session; reply_=Reply::Authenticated; return S::Ok;
	}
	bool permit(const ManagerHttpPeer& peer,std::uint32_t now){
		if(!response_.connection || !same(peer) || !allowed(peer)){ return false; }
		if(reply_==Reply::Challenge){ return owner_.pendingAttempt(peer.channel,attempt_,now); }
		if(reply_==Reply::Authenticated){ return session_ && owner_.sessionId(peer.channel,now)==session_ && owner_.authenticationResponseValid(peer.channel,attempt_,now); }
		return reply_==Reply::Closed && !owner_.authenticated(peer.channel,now);
	}
	void responseComplete(std::uint64_t connection,bool delivered,std::uint32_t now){
		if(!connection || connection!=response_.connection){ return; }
		const auto channel=response_.channel;
		const bool ok=delivered && permit(response_,now); clear();
		if(!ok){ retire(channel); }
	}
	void channelClosed(std::uint64_t channel){ if(!channel){ return; } if(response_.channel==channel){ clear(); } retire(channel); }
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* p,const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpOwnerAuth*>(p)->dispatch(req,peer,now,out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerHttpOwnerAuth*>(p)->permit(peer,now); },
			[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<ManagerHttpOwnerAuth*>(p)->responseComplete(id,delivered,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerHttpOwnerAuth*>(p)->channelClosed(channel); }};
	}
};
}
