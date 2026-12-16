#pragma once
#include "manager_bound_metadata.hpp"
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 保護台帳・CMを共有する評価構成専用。任意の台帳行・認証結果・承認証拠を受理しない。
// CSRF、通信の一意な要求番号、接続失効は上位の Secure 交換層が管理する。
template<class Service,class Bound,class Passkeys,class Clock,class Aead,class Rng> class ManagerInventoryActionRoute {
	using Self=ManagerInventoryActionRoute;
	using S=ManagerHttpStatus;
	Service& service_;
	Bound& bound_;
	Passkeys& passkeys_;
	Clock& clock_;
	Aead& aead_;
	Rng& rng_;
	ManagerHttpPeer response_{};
	ManagerWriteTarget target_{};
	std::uint32_t generation_=0,attempt_=0;
	static std::uint64_t get(const std::uint8_t* p,unsigned n){
		std::uint64_t result=0; for(unsigned i=0;i<n;++i){ result|=std::uint64_t(p[i])<<(8*i); } return result;
	}
	static void put(std::uint8_t* p,unsigned n,std::uint64_t value){
		for(unsigned i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(value>>(8*i)); }
	}
	void reset(){
		service_.discard(target_); target_={}; attempt_=generation_=0; response_={};
	}
	bool live(ManagerHttpPeer p){
		return bound_.viewCurrent(p,generation_,clock_());
	}
	static bool matches(const ManagerHttpRequest& req){
		return req.post && (req.path.equals("/api/v1/inventory-import-prepare") || req.path.equals("/api/v1/inventory-recheck-prepare") ||
			req.path.equals("/api/v1/inventory-action-auth-begin") || req.path.equals("/api/v1/inventory-action-cancel") ||
			req.path.equals("/api/v1/inventory-action-commit"));
	}
	S dispatch(const ManagerHttpRequest& req,ManagerHttpPeer peer,std::uint8_t* out,std::size_t capacity,std::size_t& written){
		written=0;
		if(!matches(req)){ return S::NotFound; }
		if(response_.connection){ return S::Busy; }
		if(!peer.connection || !peer.channel || !peer.usbManagement || peer.transport!=ManagerTransport::VerifiedHttps){ return S::Denied; }
		const auto* p=reinterpret_cast<const std::uint8_t*>(req.body.data); const auto n=req.body.size;
		if(!p){ return S::Invalid; }
		if(target_.target && !service_.reserved(target_,clock_())){ reset(); }
		const bool adding=req.path.equals("/api/v1/inventory-import-prepare");
		if(adding || req.path.equals("/api/v1/inventory-recheck-prepare")){
			if(target_.target){ return S::Busy; }
			if(n!=(adding?17u:37u) || p[n-1]!=1 || !out || capacity<8){ return S::Invalid; }
			generation_=static_cast<std::uint32_t>(get(p,4));
			if(!live(peer)){ reset(); return S::Denied; }
			if(adding){
				target_=service_.prepareImport(passkeys_,peer,generation_,get(p+4,8),static_cast<std::uint32_t>(get(p+12,4)),true,clock_,rng_);
			}else{
				recovery_inventory_detail::Id id{}; std::memcpy(id.data(),p+4,32);
				target_=service_.prepareRecheck(peer,generation_,id,true,clock_);
			}
			if(!target_.target || !bound_.consumeSelection(service_,target_,peer,generation_,clock_())){ reset(); return S::Denied; }
			put(out,8,target_.target); written=8; response_=peer; return S::Ok;
		}
		if(n!=8){ return S::Invalid; }
		if(!target_.target || target_.target!=get(p,8) || target_.channel!=peer.channel || target_.generation!=peer.generation){ return S::Denied; }
		if(!live(peer)){ reset(); return S::Denied; }
		if(req.path.equals("/api/v1/inventory-action-auth-begin")){
			if(attempt_ || !out || capacity<4){ reset(); return S::Invalid; }
			attempt_=service_.beginReauth(target_,clock_());
			if(!attempt_){ reset(); return S::Denied; }
			put(out,4,attempt_); written=4;
		}else if(req.path.equals("/api/v1/inventory-action-cancel")){
			service_.discard(target_); target_={}; attempt_=0;
		}else{
			if(!attempt_ || service_.awaiting(target_,attempt_,clock_())){ reset(); return S::Denied; }
			// 書込みは本体側が再認証と新しい物理承認を検査し、予約を一度だけ消費する。
			const auto status=service_.commit(peer,clock_,[&](ManagerHttpPeer current){ return live(current); },aead_,rng_);
			target_={}; attempt_=0;
			if(status!=OwnerLogWrite::Saved){
				reset(); return status==OwnerLogWrite::Denied?S::Denied:status==OwnerLogWrite::Conflict?S::Conflict:S::Failed;
			}
		}
		response_=peer; return S::Ok;
	}
	bool permit(ManagerHttpPeer p){
		const bool same=response_.connection && p.connection==response_.connection && p.channel==response_.channel && p.generation==response_.generation;
		return same && live(p) && (!target_.target || (service_.reserved(target_,clock_()) &&
			(!attempt_ || service_.awaiting(target_,attempt_,clock_()))));
	}
	void complete(std::uint64_t id,bool delivered){
		if(!response_.connection || id!=response_.connection){ return; }
		if(!delivered || !permit(response_) || !target_.target){ reset(); }else{ response_={}; }
	}
	void close(std::uint64_t channel){
		if(channel && (target_.channel==channel || response_.channel==channel)){ reset(); }
	}
public:
	ManagerInventoryActionRoute(Service& service,Bound& bound,Passkeys& passkeys,Clock& clock,Aead& aead,Rng& rng):
		service_(service),bound_(bound),passkeys_(passkeys),clock_(clock),aead_(aead),rng_(rng){}
	ManagerInventoryActionRoute(const Self&)=delete;
	Self& operator=(const Self&)=delete;
	~ManagerInventoryActionRoute(){ reset(); }
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* s,const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<Self*>(s)->dispatch(r,p,out,cap,n); },
			[](void* s,const ManagerHttpPeer& p,std::uint32_t){ return static_cast<Self*>(s)->permit(p); },
			[](void* s,std::uint64_t id,bool delivered,std::uint32_t){ static_cast<Self*>(s)->complete(id,delivered); },
			[](void* s,std::uint64_t channel){ static_cast<Self*>(s)->close(channel); }};
	}
};
}
