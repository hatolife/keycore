#pragma once
#include <manager_http_configuration.hpp>
#include <manager_http_history.hpp>
#include <manager_http_history_read.hpp>
namespace keycore {
// KCHIと履歴を同一の権限・予約境界に登録する。Portは信頼済み実行文脈の時計、入力停止、保存許可、適用証拠を提供する。
// 受信処理からFlashを進めない。advanceは外側タスクからだけ呼び出す。
template<class Runtime,class Store,class Port> class ManagerHttpSettingsService {
	using Configuration=ManagerHttpConfiguration<Runtime>;
	using History=ManagerHttpHistory<Store>;
	Port& port_;
	Configuration configuration_;
	ManagerHistoryWrite<Store> writer_;
	History history_;
	ManagerHttpHistoryRead<Store> read_;
public:
	ManagerHttpSettingsService(Runtime& runtime,typename Runtime::Legacy& scratch,Store& store,Port& port,std::uint32_t board,std::uint64_t device,ManagerAccess& access,ManagerOwnerSession& owner,ManagerWriteCoordinator& coordinator):port_(port),configuration_(runtime,scratch,board,access,coordinator),writer_(store,access,coordinator,device),history_(writer_,access,owner),read_(store,access,owner,coordinator,device){}
	ManagerHttpSettingsService(const ManagerHttpSettingsService&)=delete;
	ManagerHttpSettingsService& operator=(const ManagerHttpSettingsService&)=delete;
	ManagerHttpRoute configurationRoute(){
		return {this,Configuration::matches,
			[](void* p,const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ auto& self=*static_cast<ManagerHttpSettingsService*>(p); return self.configuration_.dispatch(req,peer,now,self.port_.idle(now),out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerHttpSettingsService*>(p)->configuration_.permit(peer,now); },
			[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<ManagerHttpSettingsService*>(p)->configuration_.responseComplete(id,delivered,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerHttpSettingsService*>(p)->configuration_.channelClosed(channel); }};
	}
	ManagerHttpRoute historyRoute(){
		return {this,History::matches,
			[](void* p,const ManagerHttpRequest& req,const ManagerHttpPeer& peer,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){ auto& self=*static_cast<ManagerHttpSettingsService*>(p); return self.history_.dispatch(req,peer,[&](){ return self.port_.clock(); },[&](){ return self.port_.guard(); },out,cap,n); },
			[](void* p,const ManagerHttpPeer& peer,std::uint32_t now){ return static_cast<ManagerHttpSettingsService*>(p)->history_.permit(peer,now); },
			[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<ManagerHttpSettingsService*>(p)->history_.responseComplete(id,delivered,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerHttpSettingsService*>(p)->history_.channelClosed(channel); }};
	}
	ManagerHttpRoute historyReadRoute(){ return read_.route(); }
	void advance(){
		configuration_.poll(port_.clock());
		history_.advance([&](){ return port_.clock(); },[&](){ return port_.guard(); },[&](){ return port_.current(); });
	}
};
}
