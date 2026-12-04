#pragma once
#include "manager_secret_lifecycle.hpp"
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 保存庫解除は通常ログインから独立した明示操作。鍵・資格情報・解除世代をHTTP応答へ出さない。
template<class Provider,class Aead> class ManagerHttpVaultUnlock {
	using S=ManagerHttpStatus;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerSecretLifecycle& secrets_;
	Provider& provider_;
	Aead& aead_;
	ManagerHttpPeer response_{};
	std::uint32_t session_=0;
	std::uint64_t lease_=0;
	bool valid(const ManagerHttpPeer& p){ return p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure && provider_.connected(p); }
	void clear(){ response_={}; session_=0; lease_=0; }
public:
	ManagerHttpVaultUnlock(ManagerAccess& access,ManagerOwnerSession& owner,ManagerSecretLifecycle& secrets,Provider& provider,Aead& aead):access_(access),owner_(owner),secrets_(secrets),provider_(provider),aead_(aead){}
	ManagerHttpVaultUnlock(const ManagerHttpVaultUnlock&)=delete;
	ManagerHttpVaultUnlock& operator=(const ManagerHttpVaultUnlock&)=delete;
	static bool matches(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/vault-unlock") || r.path.equals("/api/v1/vault-lock")); }
	S dispatch(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t*,std::size_t,std::size_t& written){
		written=0;
		if(!matches(r)){ return S::NotFound; }
		if(response_.connection){ return S::Busy; }
		if(!valid(p)){ return S::Denied; }
		const auto session=owner_.sessionId(p.channel,now); if(!session){ return S::Denied; }
		const bool unlock=r.path.equals("/api/v1/vault-unlock");
		if(unlock){
			if(!r.body.data || !r.body.size || r.body.size>128){ return S::Invalid; }
			if(!provider_.unlockVault(p,reinterpret_cast<const std::uint8_t*>(r.body.data),r.body.size,aead_)){ return S::Denied; }
		}else{
			if(r.body.size){ return S::Invalid; }
			secrets_.lockManager();
		}
		now=provider_.clock(); const auto lease=secrets_.managerLease(p.channel,now);
		if(!valid(p) || owner_.sessionId(p.channel,now)!=session || unlock!=(lease!=0)){ provider_.channelClosed(p.channel); return S::Denied; }
		response_=p; session_=session; lease_=lease; return S::Ok;
	}
	bool permit(const ManagerHttpPeer& p,std::uint32_t now){ return valid(p) && p.connection==response_.connection && p.channel==response_.channel && p.generation==response_.generation && session_ && owner_.sessionId(p.channel,now)==session_ && secrets_.managerLease(p.channel,now)==lease_; }
	void responseComplete(std::uint64_t id,bool delivered,std::uint32_t now){
		if(!id || id!=response_.connection){ return; }
		const auto channel=response_.channel; const bool ok=delivered && permit(response_,now); clear(); if(!ok){ provider_.channelClosed(channel); }
	}
	void channelClosed(std::uint64_t channel){ if(response_.channel==channel){ clear(); } if(channel){ provider_.channelClosed(channel); } }
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* p,const ManagerHttpRequest& r,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpVaultUnlock*>(p)->dispatch(r,peer,now,out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerHttpVaultUnlock*>(p)->permit(peer,now); },
			[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<ManagerHttpVaultUnlock*>(p)->responseComplete(id,delivered,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerHttpVaultUnlock*>(p)->channelClosed(channel); }};
	}
};
}
