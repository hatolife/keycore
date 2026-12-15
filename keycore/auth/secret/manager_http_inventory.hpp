#pragma once
#include "manager_vault_inventory_service.hpp"
#include <keycore/manager_http.hpp>
#include <keycore/manager_http_response.hpp>
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 検証済みHTTP交換層からのみ呼ぶ。Clockは単調ミリ秒時計とし、全依存は同じ所有者・保存庫に属する。
// 本文に内部照合表・鍵・任意の保存候補を受け付けない。製品capabilityが未成立ならルートを登録しない。
template<std::size_t Capacity,class Service,class Clock,class Aead,class Rng> class ManagerInventoryHttpRoute {
	using S=ManagerHttpStatus;
	ManagerAccess& access_; ManagerOwnerSession& owner_; ManagerSecretLifecycle& lifecycle_;
	Service& service_; Clock& clock_; Aead& aead_; Rng& rng_;
	ManagerHttpPeer response_{}; std::uint32_t session_=0; std::uint64_t lease_=0; bool denied_=false;
	bool peer(const ManagerHttpPeer& p) const{ return p.usbManagement && p.channel && p.transport==ManagerTransport::VerifiedHttps && p.generation==access_.generation() && access_.mode()==ManagerMode::Secure; }
	static std::uint32_t read(const char* p,unsigned n){ std::uint32_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint32_t(static_cast<unsigned char>(p[i]))<<(8*i); } return v; }
	static S status(OwnerLogWrite r){ switch(r){ case OwnerLogWrite::Saved: return S::Ok; case OwnerLogWrite::Denied: return S::Denied; case OwnerLogWrite::Conflict: return S::Conflict; case OwnerLogWrite::Full: return S::Busy; default: return S::Failed; } }
public:
	ManagerInventoryHttpRoute(ManagerAccess& access,ManagerOwnerSession& owner,ManagerSecretLifecycle& lifecycle,Service& service,Clock& clock,Aead& aead,Rng& rng):access_(access),owner_(owner),lifecycle_(lifecycle),service_(service),clock_(clock),aead_(aead),rng_(rng){}
	ManagerInventoryHttpRoute(const ManagerInventoryHttpRoute&)=delete;
	ManagerInventoryHttpRoute& operator=(const ManagerInventoryHttpRoute&)=delete;
	void clearResponse(){ response_={}; session_=0; lease_=0; denied_=false; }
	void channelClosed(std::uint64_t channel){ if(response_.channel==channel){ clearResponse(); } lifecycle_.channelClosed(channel); }
	static bool matches(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/inventory-read") || r.path.equals("/api/v1/inventory-metadata-edit")); }
	// 送信直前にも同一ログイン・同一解除世代を確認する。再解除による古い応答の復活を拒否する。
	bool permit(const ManagerHttpPeer& p,std::uint32_t now){
		if(denied_ || !peer(p) || !p.connection || p.connection!=response_.connection || p.channel!=response_.channel || p.generation!=response_.generation || !session_ || owner_.sessionId(p.channel,now)!=session_ || !lease_ || lifecycle_.managerLease(p.channel,now)!=lease_ || !service_.permitResponse(p,now)){ denied_=true; return false; }
		return true;
	}
	S dispatch(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t capacity,std::size_t& written){
		clearResponse(); written=0;
		if(!matches(r)){ return S::NotFound; }
		if(!peer(p) || !p.connection){ return S::Denied; }
		const auto session=owner_.sessionId(p.channel,clock_()); const auto lease=lifecycle_.managerLease(p.channel,clock_());
		if(!session || !lease){ return S::Denied; }
		if(r.path.equals("/api/v1/inventory-read")){
			if(r.body.size || !out || capacity<Capacity+4){ return S::Invalid; }
			SecretBuffer<Capacity> doc; std::size_t size=0; std::uint32_t generation=0;
			if(!service_.readInventory(p,doc,size,generation,clock_,aead_)){ return S::Failed; }
			if(!generation || !size || size>Capacity){ return S::Failed; }
			for(unsigned i=0;i<4;++i){ out[i]=static_cast<std::uint8_t>(generation>>(8*i)); }
			std::memcpy(out+4,doc.data(),size); written=size+4;
		}else{
			// 世代4B、台帳ID32B、メモ長2B、ラベル長2B、UTF-8文字列の順とする。
			const auto* body=r.body.data; if(!body || r.body.size<40 || r.body.size>2600){ return S::Invalid; }
			const auto cn=read(body+36,2),ln=read(body+38,2); if(cn>2048 || ln>512 || r.body.size!=40u+cn+ln){ return S::Invalid; }
			std::array<char,33> id{}; std::memcpy(id.data(),body+4,32);
			const auto* text=reinterpret_cast<const std::uint8_t*>(body+40);
			if(!read(body,4) || !inventory_schema_detail::text(text,cn,512,false,false) || !inventory_schema_detail::text(text+cn,ln,128,false,false)){ return S::Invalid; }
			for(unsigned i=0;i<32;++i){ if(!((id[i]>='0'&&id[i]<='9')||(id[i]>='a'&&id[i]<='f'))){ return S::Invalid; } }
			const auto result=service_.editMetadata(p,read(body,4),id,text,cn,text+cn,ln,clock_,aead_,rng_);
			if(result==OwnerLogWrite::Uncertain && lifecycle_.managerLease(p.channel,clock_())==lease){ lifecycle_.lockManager(); }
			if(result!=OwnerLogWrite::Saved){ return status(result); }
		}
		response_=p; session_=session; lease_=lease;
		if(!permit(p,clock_())){ if(out){ volatile std::uint8_t* b=out; for(std::size_t i=0;i<written;++i){ b[i]=0; } } written=0; return S::Failed; }
		return S::Ok;
	}
	// 失敗した配送に属する解除世代だけを失効させる。確定済み保存を取り消したとは扱わない。
	void responseComplete(std::uint64_t connection,bool delivered,std::uint32_t now){
		if(!connection || connection!=response_.connection){ return; }
		const auto channel=response_.channel,lease=lease_;
		const bool ok=delivered && permit(response_,now); clearResponse();
		if(!ok && lease && lifecycle_.managerLease(channel,now)==lease){ lifecycle_.lockManager(); }
	}
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* p,const ManagerHttpRequest& r,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerInventoryHttpRoute*>(p)->dispatch(r,peer,now,out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerInventoryHttpRoute*>(p)->permit(peer,now); },
			[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<ManagerInventoryHttpRoute*>(p)->responseComplete(id,delivered,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerInventoryHttpRoute*>(p)->channelClosed(channel); }};
	}
};
}
