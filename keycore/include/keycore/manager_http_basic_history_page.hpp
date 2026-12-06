#pragma once
#include <keycore/manager_http_history_ui.hpp>
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 既存設定・履歴サービスを読取り専用Basic評価構成に配線する。Portは管理USBのready/clock/randomを提供する。
// ルートのcontextとPortは本インスタンスより長寿命とし、通信と設定は同一実行文脈で直列処理する。
template<class Port> class ManagerHttpBasicHistoryPage {
	ManagerAccess& access_;
	Port& port_;
	static bool configuration(const ManagerHttpRequest& req){ return req.post && req.path.equals("/api/v1/configuration"); }
	static bool history(const ManagerHttpRequest& req){ return req.post && req.path.equals("/api/v1/history-diagnostic"); }
	// 既存の配送・失効コールバックは維持し、公開するパスだけを固定する。
	static ManagerHttpRoute restrictRoute(ManagerHttpRoute route,bool (*matches)(const ManagerHttpRequest&),const char* path){
		if(!route.context || !route.matches || !route.dispatch || !route.permit || !route.complete || !route.closed || !route.matches({true,{path,std::strlen(path)}, {}})){ return {}; }
		route.matches=matches; return route;
	}
	const ManagerHttpRoute routes_[2];
	ManagerHttpRouter<2> router_;
	bool ready(){ return routes_[0].context && routes_[1].context && port_.ready() && access_.mode()==ManagerMode::Basic; }
	bool linkPermit(const ManagerHttpPeer& p){ return ready() && p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::Http && access_.admit(ManagerOperation::PublicInfo,{p.transport,false,false,false,false,p.generation}); }
public:
	ManagerHttpBasicHistoryPage(ManagerAccess& access,Port& port,ManagerHttpRoute config,ManagerHttpRoute diagnostic):access_(access),port_(port),routes_{restrictRoute(config,configuration,"/api/v1/configuration"),restrictRoute(diagnostic,history,"/api/v1/history-diagnostic")},router_(access,routes_){}
	ManagerHttpBasicHistoryPage(const ManagerHttpBasicHistoryPage&)=delete;
	ManagerHttpBasicHistoryPage& operator=(const ManagerHttpBasicHistoryPage&)=delete;
	std::uint32_t clock(){ return port_.clock(); }
	bool random(std::uint8_t* out,std::size_t size){ return ready() && port_.random(out,size); }
	bool render(const ManagerHttpRequest& req,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& written){
		written=0;
		if(!linkPermit(p) || !router_.beginUi(p)){ return false; }
		if(ManagerHttpHistoryUi::render(req,access_,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,cap,written)==ManagerUiResult::Ok){ return true; }
		router_.responseComplete(p.connection,false,clock()); return false;
	}
	ManagerHttpStatus api(const ManagerHttpRequest& req,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& written){
		written=0;
		if(!linkPermit(p)){ return ManagerHttpStatus::Denied; }
		return router_.dispatch(req,p,now,out,cap,written);
	}
	bool permit(const ManagerHttpPeer& p){ return linkPermit(p) && router_.permit(p,clock()); }
	void responseComplete(std::uint64_t id,bool ok){ router_.responseComplete(id,ok && ready(),clock()); }
	void channelClosed(std::uint64_t id){ router_.channelClosed(id,clock()); }
};
}
