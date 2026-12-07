#pragma once
#include <configuration.hpp>
#include <keymap_image.hpp>
#include <history_resize_confirmation.hpp>
#include <algorithm>
#include <cstring>
#include <keycore/manager_http_router.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 確定済み履歴の診断と、明示接続時のみ選択された非機密設定画像を返す。Flash操作は公開しない。
template<class Store> class ManagerHttpHistoryRead {
	using S=ManagerHttpStatus;
	Store& store_;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerWriteCoordinator& coordinator_;
	ManagerHttpPeer response_{};
	ConfigPacket baseline_{};
	std::uint32_t session_=0;
	const std::uint64_t device_;
	// 既存の診断専用ストアは設定画像の取得を提供しない。
	template<class Storage,class Guard> static auto readImage(Storage& s,HistoryResizeContext c,std::uint32_t id,std::uint8_t* out,std::size_t cap,std::size_t& n,Guard guard,int)->decltype(s.readCommittedHistoryImage(c,id,out,cap,n,guard)){ return s.readCommittedHistoryImage(c,id,out,cap,n,guard); }
	template<class Storage,class Guard> static bool readImage(Storage&,HistoryResizeContext,std::uint32_t,std::uint8_t*,std::size_t,std::size_t&,Guard,long){ return false; }
	template<class Storage> static auto capacityInfo(Storage& s,const ConfigPacket& req,ConfigPacket& out,int)->decltype(s.capacityDiagnostic(req,out)){ return s.capacityDiagnostic(req,out); }
	template<class Storage> static std::uint8_t capacityInfo(Storage&,const ConfigPacket&,ConfigPacket&,long){ return 2; }
	void clear(){ response_={}; baseline_={}; session_=0; }
	bool allowed(const ManagerHttpPeer& p,std::uint32_t now,std::uint32_t& session){
		session=0;
		if(!p.connection || !p.channel || !p.usbManagement || !coordinator_.usesAccess(access_) || !access_.admit(ManagerOperation::ReadKeymap,{p.transport,false,false,false,false,p.generation})){ return false; }
		if(access_.mode()==ManagerMode::Basic){ return p.transport==ManagerTransport::Http; }
		if(access_.mode()!=ManagerMode::Secure || p.transport!=ManagerTransport::VerifiedHttps){ return false; }
		session=owner_.sessionId(p.channel,now); return session!=0;
	}
	bool same(const ManagerHttpPeer& p) const{ return response_.connection && p.connection==response_.connection && p.channel==response_.channel && p.generation==response_.generation && p.transport==response_.transport && p.usbManagement==response_.usbManagement; }
	static S status(std::uint8_t value){
		switch(value){
		case 0: return S::Ok;
		case 2: return S::Invalid;
		case 4: return S::Denied;
		case 7: return S::Conflict;
		default: return S::Failed;
		}
	}
public:
	ManagerHttpHistoryRead(Store& store,ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator,std::uint64_t device=0):store_(store),access_(access),owner_(owner),coordinator_(coordinator),device_(device){}
	ManagerHttpHistoryRead(const ManagerHttpHistoryRead&)=delete;
	ManagerHttpHistoryRead& operator=(const ManagerHttpHistoryRead&)=delete;
	static bool matches(const ManagerHttpRequest& req){ return req.post && (req.path.equals("/api/v1/history-diagnostic") || req.path.equals("/api/v1/history-image")); }
	S dispatch(const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t capacity,std::size_t& written){
		written=0; clear();
		if(!matches(req)){ return S::NotFound; }
		std::uint32_t session=0;
		if(!allowed(peer,now,session)){ return S::Denied; }
		if(req.path.equals("/api/v1/history-image")){
			if(!device_){ return S::NotFound; }
			if(!req.body.data || req.body.size!=8 || !out){ return S::Invalid; }
			const auto* data=reinterpret_cast<const std::uint8_t*>(req.body.data);
			const auto revision=imageRead32(data),id=imageRead32(data+4);
			if(!revision || !id){ return S::Invalid; }
			const auto ticket=coordinator_.beginRead(now); if(!ticket){ return S::Busy; }
			store_.diagnostic(baseline_);
			std::uint32_t current=0;
			auto guard=[&](){ ConfigPacket after{}; store_.diagnostic(after); return after==baseline_ && allowed(peer,now,current) && current==session; };
			const bool sameRevision=(baseline_[4]==3 || baseline_[4]==5) && baseline_[9] && imageRead32(baseline_.data()+12)==revision;
			const bool ok=sameRevision && readImage(store_,{device_,peer.channel,revision},id,out,capacity,written,guard,0);
			const bool released=coordinator_.finishRead(ticket);
			if(!ok || !released || !guard() || !written){ if(written<=capacity){ std::fill_n(out,written,0); } written=0; clear(); return sameRevision?S::Failed:S::Conflict; }
			response_=peer; session_=session; return S::Ok;
		}
		if(!req.body.data || req.body.size!=ConfigPacket{}.size() || !out || capacity<ConfigPacket{}.size()){ return S::Invalid; }
		ConfigPacket request{},result{}; std::memcpy(request.data(),req.body.data,request.size());
		if(request[0]!=1 || request[1]<20 || request[1]>23 || request[3]){ return S::Invalid; }
		std::size_t reserved=10; if(request[1]==20){ reserved=4; }else if(request[1]==23){ reserved=8; }
		for(std::size_t i=reserved;i<request.size();++i){ if(request[i]){ return S::Invalid; } }
		if((request[1]==21 && request[9]) || (request[1]==22 && request[9]>=4)){ return S::Invalid; }
		const auto ticket=coordinator_.beginRead(now); if(!ticket){ return S::Busy; }
		store_.diagnostic(baseline_); std::copy_n(request.begin(),3,result.begin());
		auto code=S::Ok;
		if(request[1]==20){ store_.diagnostic(result); }
		else if(request[1]==21){ code=status(store_.entryDiagnostic(request,result)); }
		else if(request[1]==22){ code=status(store_.entryName(request,result)); }else{ code=status(capacityInfo(store_,request,result,0)); }
		ConfigPacket after{}; store_.diagnostic(after);
		if(!coordinator_.finishRead(ticket) || after!=baseline_){ clear(); return S::Failed; }
		if(code!=S::Ok){ clear(); return code; }
		std::uint32_t current=0;
		if(!allowed(peer,now,current) || current!=session){ clear(); return S::Denied; }
		response_=peer; session_=session; std::copy(result.begin(),result.end(),out); written=result.size(); return S::Ok;
	}
	// 配送中の世代変更・ログアウト・確定状態の変更を拒否する。応答に古い一覧を混在させない。
	bool permit(const ManagerHttpPeer& p,std::uint32_t now){
		std::uint32_t session=0;
		if(!same(p) || !allowed(p,now,session) || session!=session_){ return false; }
		const auto ticket=coordinator_.beginRead(now); if(!ticket){ return false; }
		ConfigPacket current{}; store_.diagnostic(current);
		return coordinator_.finishRead(ticket) && current==baseline_;
	}
	void responseComplete(std::uint64_t connection){ if(connection && connection==response_.connection){ clear(); } }
	void channelClosed(std::uint64_t channel){ if(channel && channel==response_.channel){ clear(); } coordinator_.channelClosed(channel); }
	// 共通ルーターに登録するための固定コールバックを生成する。
	ManagerHttpRoute route(){
		return {this,matches,
			[](void* p,const ManagerHttpRequest& r,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpHistoryRead*>(p)->dispatch(r,peer,now,out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerHttpHistoryRead*>(p)->permit(peer,now); },
			[](void* p,std::uint64_t id,bool,std::uint32_t){ static_cast<ManagerHttpHistoryRead*>(p)->responseComplete(id); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerHttpHistoryRead*>(p)->channelClosed(channel); }};
	}
};
}
