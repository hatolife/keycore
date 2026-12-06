#pragma once
#include <configuration.hpp>
#include <algorithm>
#include <cstring>
#include <keycore/manager_http_router.hpp>
#include <keycore/manager_write_coordinator.hpp>
namespace keycore {
// 確定済み履歴の診断・項目メタデータのみを既存op20/21/22形式で返す。設定画像・Flash操作は公開しない。
template<class Store> class ManagerHttpHistoryRead {
	using S=ManagerHttpStatus;
	Store& store_;
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	ManagerWriteCoordinator& coordinator_;
	ManagerHttpPeer response_{};
	ConfigPacket baseline_{};
	std::uint32_t session_=0;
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
	ManagerHttpHistoryRead(Store& store,ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator):store_(store),access_(access),owner_(owner),coordinator_(coordinator){}
	ManagerHttpHistoryRead(const ManagerHttpHistoryRead&)=delete;
	ManagerHttpHistoryRead& operator=(const ManagerHttpHistoryRead&)=delete;
	static bool matches(const ManagerHttpRequest& req){ return req.post && req.path.equals("/api/v1/history-diagnostic"); }
	S dispatch(const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t capacity,std::size_t& written){
		written=0; clear();
		if(!matches(req)){ return S::NotFound; }
		std::uint32_t session=0;
		if(!allowed(peer,now,session)){ return S::Denied; }
		if(!req.body.data || req.body.size!=ConfigPacket{}.size() || !out || capacity<ConfigPacket{}.size()){ return S::Invalid; }
		ConfigPacket request{},result{}; std::memcpy(request.data(),req.body.data,request.size());
		if(request[0]!=1 || request[1]<20 || request[1]>22 || request[3]){ return S::Invalid; }
		std::size_t reserved=10; if(request[1]==20){ reserved=4; }
		for(std::size_t i=reserved;i<request.size();++i){ if(request[i]){ return S::Invalid; } }
		if((request[1]==21 && request[9]) || (request[1]==22 && request[9]>=4)){ return S::Invalid; }
		const auto ticket=coordinator_.beginRead(now); if(!ticket){ return S::Busy; }
		store_.diagnostic(baseline_); std::copy_n(request.begin(),3,result.begin());
		auto code=S::Ok;
		if(request[1]==20){ store_.diagnostic(result); }
		else if(request[1]==21){ code=status(store_.entryDiagnostic(request,result)); }
		else{ code=status(store_.entryName(request,result)); }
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
