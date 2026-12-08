#pragma once
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_http.hpp>
#include <keycore/manager_http_response.hpp>
namespace keycore {
// 静的に登録された製品サービスだけを配送する。各ルートは自分の操作権限と応答寿命を検査する。
struct ManagerHttpRoute {
	void* context=nullptr;
	bool (*matches)(const ManagerHttpRequest&)=nullptr;
	ManagerHttpStatus (*dispatch)(void*,const ManagerHttpRequest&,const ManagerHttpPeer&,std::uint32_t,std::uint8_t*,std::size_t,std::size_t&)=nullptr;
	bool (*permit)(void*,const ManagerHttpPeer&,std::uint32_t)=nullptr;
	void (*complete)(void*,std::uint64_t,bool,std::uint32_t)=nullptr;
	void (*closed)(void*,std::uint64_t)=nullptr;
};
// 単一HTTP交換の要求番号に配送先を拘束する。ルート表・依存サービスは長寿命とし、再入しない。
// GETとエラーは機密本文を含まない。成功応答には登録ルートの送信許可が必要となる。
template<std::size_t Count> class ManagerHttpRouter {
	using S=ManagerHttpStatus;
	ManagerAccess& access_;
	const ManagerHttpRoute (&routes_)[Count];
	const ManagerHttpRoute* route_=nullptr;
	ManagerHttpPeer peer_{};
	std::uint64_t last_=0;
	bool denied_=false;
	bool allowed(const ManagerHttpPeer& p) const{
		return p.connection && p.channel && p.usbManagement && (p.transport==ManagerTransport::Http || p.transport==ManagerTransport::VerifiedHttps) && access_.admit(ManagerOperation::PublicInfo,{p.transport,false,false,false,false,p.generation});
	}
	bool same(const ManagerHttpPeer& p) const{
		return p.connection && p.connection==peer_.connection && p.channel==peer_.channel && p.generation==peer_.generation && p.transport==peer_.transport && p.usbManagement==peer_.usbManagement;
	}
	bool begin(const ManagerHttpPeer& p){
		if(peer_.connection || p.connection<=last_ || !allowed(p)){ return false; }
		last_=p.connection; peer_=p; denied_=false; return true;
	}
	static void wipe(std::uint8_t* out,std::size_t n){ if(out){ volatile std::uint8_t* p=out; for(std::size_t i=0;i<n;++i){ p[i]=0; } } }
	void cancelRoute(std::uint32_t now){ const auto* route=route_; route_=nullptr; if(route && route->complete){ route->complete(route->context,peer_.connection,false,now); } }
public:
	ManagerHttpRouter(ManagerAccess& access,const ManagerHttpRoute (&routes)[Count]):access_(access),routes_(routes){}
	ManagerHttpRouter(const ManagerHttpRouter&)=delete;
	ManagerHttpRouter& operator=(const ManagerHttpRouter&)=delete;
	bool beginUi(const ManagerHttpPeer& p){ return begin(p); }
	S dispatch(const ManagerHttpRequest& req,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& written){
		written=0;
		if(!req.post || !begin(p)){ return S::Denied; }
		if((cap && !out) || (req.body.size && !req.body.data)){ return S::Invalid; }
		const ManagerHttpRoute* found=nullptr;
		for(const auto& r:routes_){ if(r.matches && r.matches(req)){ if(found){ return S::Failed; } found=&r; } }
		if(!found){ return S::NotFound; }
		if(!found->dispatch || !found->permit){ return S::Failed; }
		route_=found;
		const auto result=found->dispatch(found->context,req,p,now,out,cap,written);
		if(result!=S::Ok || written>cap || written>ManagerHttpResponse::MaxBody){
			wipe(out,cap); written=0; cancelRoute(now); return result==S::Ok?S::Failed:result;
		}
		return S::Ok;
	}
	// 上位通信層が失効を検出した場合も、同じ要求に限って再許可を禁止する。
	void revokeResponse(const ManagerHttpPeer& p){ if(same(p)){ denied_=true; } }
	// 一度失効した応答は再許可しない。別要求の通知は現在の配送先を変更しない。
	bool permit(const ManagerHttpPeer& p,std::uint32_t now){
		if(!same(p) || denied_){ return false; }
		if(!allowed(p) || (route_ && !route_->permit(route_->context,p,now))){ denied_=true; return false; }
		return true;
	}
	// TCPの完了通知を同じ要求のルートに一度だけ渡す。エラー応答の配送を操作成功にしない。
	bool responseComplete(std::uint64_t id,bool delivered,std::uint32_t now){
		if(!id || id!=peer_.connection){ return false; }
		const bool ok=delivered && permit(peer_,now); const auto* route=route_;
		peer_={}; route_=nullptr; denied_=false;
		if(route && route->complete){ route->complete(route->context,id,ok,now); }
		return ok;
	}
	void channelClosed(std::uint64_t channel,std::uint32_t now){
		if(!channel){ return; }
		if(peer_.channel==channel){ responseComplete(peer_.connection,false,now); }
		for(const auto& r:routes_){ if(r.closed){ r.closed(r.context,channel); } }
	}
};
}
