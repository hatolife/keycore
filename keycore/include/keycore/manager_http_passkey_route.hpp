#pragma once
#include <keycore/manager_http_passkeys.hpp>
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 0024の交換層から呼ぶ専用ルート。Cmは独立したCM認証の生存中の世代を返し、未認証なら0を返す。
// 同じAccess/Owner/Coordinator/Backendを使用し、単一実行文脈で再入しない。
template<class Backend,class Cm> class ManagerPasskeyHttpRoute {
	using S=ManagerHttpStatus;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerPasskeys<Backend>& service_;
	ManagerHttpPasskeys<Backend> http_;
	Cm& cm_;
	ManagerHttpPeer response_{};
	std::uint32_t session_=0;
	std::uint64_t lease_=0,responseFido_=0,responseView_=0,responseTarget_=0;
	std::uint32_t responseAttempt_=0;
	ManagerHttpPeer bound_{};
	std::uint32_t boundSession_=0;
	std::uint64_t boundLease_=0;
	static std::uint64_t number(const std::uint8_t* p,unsigned n){ std::uint64_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint64_t(p[i])<<(8*i); } return v; }
	void clearBinding(){ service_.invalidate(); bound_={}; boundSession_=0; boundLease_=0; }
	// 古い応答が失効しても、新しく取得した独立CM世代まで失効させない。
	void failResponse(std::uint32_t now){
		const auto response=response_; const auto session=session_; const auto lease=lease_;
		clearResponse();
		if(lease && boundLease_==lease && bound_.channel==response.channel && boundSession_==session){ clearBinding(); }
		if(lease && cm_.lease(response,session,now)==lease){ cm_.invalidate(); }
	}
	bool peer(const ManagerHttpPeer& p) const{ return p.usbManagement && p.channel && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure; }
	bool same(const ManagerHttpPeer& p) const{ return peer(p) && p.connection && response_.connection==p.connection && response_.channel==p.channel && response_.generation==p.generation && response_.transport==p.transport; }
public:
	ManagerPasskeyHttpRoute(ManagerAccess& access,ManagerOwnerSession& owner,ManagerPasskeys<Backend>& service,Cm& cm):access_(access),owner_(owner),service_(service),http_(service),cm_(cm){}
	bool usesCm(const ManagerAccess& access,const ManagerOwnerSession& owner,const Cm& cm) const{
		return &access_==&access && &owner_==&owner && &cm_==&cm;
	}
	ManagerPasskeyHttpRoute(const ManagerPasskeyHttpRoute&)=delete;
	ManagerPasskeyHttpRoute& operator=(const ManagerPasskeyHttpRoute&)=delete;
	// 応答の許可は要求ごとに消去する。予約の取消とは別の処理とする。
	void clearResponse(){ response_={}; session_=0; lease_=responseFido_=responseView_=responseTarget_=0; responseAttempt_=0; }
	void channelClosed(std::uint64_t channel){ if(response_.channel==channel){ clearResponse(); } if(bound_.channel==channel){ clearBinding(); } service_.channelClosed(channel); cm_.channelClosed(channel); }
	void invalidate(){ clearResponse(); clearBinding(); cm_.invalidate(); }
	void poll(std::uint32_t now){ cm_.poll(now); service_.poll(now); if(boundLease_ && cm_.lease(bound_,boundSession_,now)!=boundLease_){ clearResponse(); clearBinding(); } }
	static bool matches(const ManagerHttpRequest& req){
		if(!req.post){ return false; }
		return req.path.equals("/api/v1/passkeys-cm-authenticate") || req.path.equals("/api/v1/passkeys-open") || req.path.equals("/api/v1/passkeys-read") || req.path.equals("/api/v1/passkeys-delete-prepare") || req.path.equals("/api/v1/passkeys-delete-auth-begin") || req.path.equals("/api/v1/passkeys-delete-commit") || req.path.equals("/api/v1/passkeys-delete-cancel");
	}
	// 成功応答の配送まで同じ所有者ログインと独立CM権限に拘束する。
	bool permit(const ManagerHttpPeer& p,std::uint32_t now){
		poll(now); if(!response_.connection){ return false; }
		if(!responseFido_ || responseFido_!=service_.currentFidoGeneration() || !same(p) || !session_ || owner_.sessionId(p.channel,now)!=session_ || !lease_ || cm_.lease(p,session_,now)!=lease_ || (responseView_ && !service_.viewResponseValid(p,responseView_,now)) || (responseTarget_ && !service_.deletionResponseValid(p,responseTarget_,responseAttempt_,now))){ failResponse(now); return false; }
		return true;
	}
	// 台帳の内部取込み・照合専用。HTTPパスとして公開せず、現在のCM世代と選択を確認する。
	template<class Visit> ManagerPasskeyResult inspectSelected(const ManagerHttpPeer& p,std::uint64_t view,std::uint32_t index,std::uint32_t now,Visit visit,ManagerPasskeyInfo* catalog=nullptr){
		if(catalog){ *catalog={}; }
		poll(now);
		if(!peer(p) || p.channel!=bound_.channel || p.generation!=bound_.generation || !boundLease_ || owner_.sessionId(p.channel,now)!=boundSession_ || cm_.lease(p,boundSession_,now)!=boundLease_){ return ManagerPasskeyResult::Denied; }
		return service_.inspectSelected(p,view,index,now,visit,catalog);
	}
	S dispatch(const ManagerHttpRequest& req,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t capacity,std::size_t& written){
		clearResponse(); written=0; poll(now);
		if(!matches(req)){ return S::NotFound; }
		if(!peer(p) || !p.connection){ return S::Denied; }
		const auto session=owner_.sessionId(p.channel,now); if(!session){ return S::Denied; }
		if(req.path.equals("/api/v1/passkeys-cm-authenticate")){
			// PINは検証済みHTTPS受信枠の借用だけ。交換層が処理終了時に消去する。
			if(!req.body.data || !req.body.size || req.body.size>63){ return S::Invalid; }
			clearBinding();
			if(!cm_.authenticate(p,reinterpret_cast<const std::uint8_t*>(req.body.data),req.body.size,[&](){ return service_.currentTime(now); })){ return S::Denied; }
			now=service_.currentTime(now);
			const auto fresh=cm_.lease(p,session,now);
			if(!fresh){ return S::Denied; }
			response_=bound_=p; session_=boundSession_=session; lease_=boundLease_=fresh; responseFido_=service_.currentFidoGeneration();
			return S::Ok;
		}
		const auto lease=cm_.lease(p,session,now); if(!lease){ clearBinding(); return S::Denied; }
		if(bound_.channel!=p.channel || bound_.generation!=p.generation || boundSession_!=session || boundLease_!=lease){ clearBinding(); bound_=p; boundSession_=session; boundLease_=lease; }
		const auto result=http_.handle(req,p,now,out,capacity,written);
		if(result!=ManagerPasskeyResult::Ok){ written=0; return http_.status(result); }
		response_=p; session_=session; lease_=lease; responseFido_=service_.currentFidoGeneration();
		if(req.path.equals("/api/v1/passkeys-open")){ responseView_=number(out,8); }
		else if(req.path.equals("/api/v1/passkeys-read")){ responseView_=number(reinterpret_cast<const std::uint8_t*>(req.body.data),8); }
		else if(req.path.equals("/api/v1/passkeys-delete-prepare")){ responseTarget_=number(out,8); }
		else if(req.path.equals("/api/v1/passkeys-delete-auth-begin")){ responseTarget_=number(reinterpret_cast<const std::uint8_t*>(req.body.data),8); responseAttempt_=static_cast<std::uint32_t>(number(out,4)); }
		if(!permit(p,service_.currentTime(now))){ if(out){ volatile std::uint8_t* b=out; for(std::size_t i=0;i<written;++i){ b[i]=0; } } written=0; return S::Failed; }
		return S::Ok;
	}
	// 配送に失敗した場合は同じCM権限と削除予約を破棄し、確定を再実行しない。
	void responseComplete(std::uint64_t connection,bool delivered,std::uint32_t now){
		if(!connection || connection!=response_.connection){ return; }
		if(!delivered){ failResponse(now); return; }
		if(!permit(response_,now)){ return; }
		clearResponse();
	}
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* p,const ManagerHttpRequest& r,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerPasskeyHttpRoute*>(p)->dispatch(r,peer,now,out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerPasskeyHttpRoute*>(p)->permit(peer,now); },
			[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<ManagerPasskeyHttpRoute*>(p)->responseComplete(id,delivered,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerPasskeyHttpRoute*>(p)->channelClosed(channel); }};
	}
};
}
