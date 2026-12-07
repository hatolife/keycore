#pragma once
#include <keycore/manager_http_configuration_ui.hpp>
#include <keycore/manager_http_history_ui.hpp>
#include <keycore/manager_http_router.hpp>
#include <initializer_list>
namespace keycore {
// 設定編集・明示保存と確定履歴の読取り。再認証・機密APIは登録しない。
// Portと設定サービスは本インスタンスより長寿命とし、物理承認と設定処理を直列化する。
template<class Port> class ManagerHttpBasicConfigurationPage {
	ManagerAccess& access_;
	Port& port_;
	static bool configuration(const ManagerHttpRequest& req){
		return req.post && (req.path.equals("/api/v1/configuration") || req.path.equals("/api/v1/configuration-prepare-edit") || req.path.equals("/api/v1/configuration-commit") || req.path.equals("/api/v1/configuration-cancel"));
	}
	static bool splitConfiguration(const ManagerHttpRequest& req){
		return configuration(req) || (req.post && (req.path.equals("/api/v1/configuration-prepare-base") || req.path.equals("/api/v1/configuration-prepare-candidate")));
	}
	static bool history(const ManagerHttpRequest& req){
		return req.post && (req.path.equals("/api/v1/history-prepare") || req.path.equals("/api/v1/history-save-prepare-edit") || req.path.equals("/api/v1/history-commit") || req.path.equals("/api/v1/history-cancel") || req.path.equals("/api/v1/history-status"));
	}
	static ManagerHttpRoute restrictRoute(ManagerHttpRoute route,bool save){
		if(!route.context || !route.matches || !route.dispatch || !route.permit || !route.complete || !route.closed){ return {}; }
		const char* config[]={"/api/v1/configuration","/api/v1/configuration-prepare-edit","/api/v1/configuration-commit","/api/v1/configuration-cancel"};
		const char* writes[]={"/api/v1/history-save-prepare-edit","/api/v1/history-commit","/api/v1/history-cancel","/api/v1/history-status"};
		for(std::size_t i=0;i<4;++i){ const auto* path=save?writes[i]:config[i];
			if(!route.matches({true,{path,std::strlen(path)}, {}})){ return {}; }
		}
		const char* edit="/api/v1/history-prepare";
		if(save && !route.matches({true,{edit,std::strlen(edit)}, {}})){ return {}; }
		const char* base="/api/v1/configuration-prepare-base"; const char* candidate="/api/v1/configuration-prepare-candidate";
		const bool split=!save && route.matches({true,{base,std::strlen(base)},{}}) && route.matches({true,{candidate,std::strlen(candidate)},{}});
		route.matches=save?history:(split?splitConfiguration:configuration); return route;
	}
	static bool diagnostic(const ManagerHttpRequest& req){ return req.post && (req.path.equals("/api/v1/history-diagnostic") || req.path.equals("/api/v1/history-image")); }
	static ManagerHttpRoute restrictDiagnostic(ManagerHttpRoute route){
		const char* path="/api/v1/history-diagnostic";
		if(!route.context || !route.matches || !route.dispatch || !route.permit || !route.complete || !route.closed || !route.matches({true,{path,std::strlen(path)}, {}})){ return {}; }
		const char* image="/api/v1/history-image";
		if(!route.matches({true,{image,std::strlen(image)}, {}})){ return {}; }
		route.matches=diagnostic; return route;
	}
	const ManagerHttpRoute routes_[3];
	ManagerHttpRouter<3> router_;
	bool ready(){ return routes_[0].context && routes_[1].context && routes_[2].context && port_.ready() && access_.mode()==ManagerMode::Basic; }
	bool linkPermit(const ManagerHttpPeer& p){ return ready() && p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::Http && access_.admit(ManagerOperation::PublicInfo,{p.transport,false,false,false,false,p.generation}); }
public:
	ManagerHttpBasicConfigurationPage(ManagerAccess& access,Port& port,ManagerHttpRoute config,ManagerHttpRoute save,ManagerHttpRoute read):access_(access),port_(port),routes_{restrictRoute(config,false),restrictRoute(save,true),restrictDiagnostic(read)},router_(access,routes_){}
	ManagerHttpBasicConfigurationPage(const ManagerHttpBasicConfigurationPage&)=delete;
	ManagerHttpBasicConfigurationPage& operator=(const ManagerHttpBasicConfigurationPage&)=delete;
	std::uint32_t clock(){ return port_.clock(); }
	bool random(std::uint8_t* out,std::size_t size){ return ready() && port_.random(out,size); }
	bool render(const ManagerHttpRequest& req,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& written,ManagerHttpView* tail=nullptr){
		written=0; if(tail){ *tail={}; }
		if(!linkPermit(p) || !router_.beginUi(p)){ return false; }
		const auto result=req.path.equals("/history")?ManagerHttpHistoryUi::render(req,access_,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,cap,written,true,tail):ManagerHttpConfigurationUi::render(req,access_,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,cap,written,tail);
		if(result==ManagerUiResult::Ok){ return true; }
		router_.responseComplete(p.connection,false,clock()); return false;
	}
	ManagerHttpStatus api(const ManagerHttpRequest& req,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& written){
		written=0;
		if(!linkPermit(p)){ return ManagerHttpStatus::Denied; }
		// 明示終了は配送完了後にチャネル側で失効し、予約を取り消す。
		if(req.post && req.path.equals("/api/v1/ui-close")){
			if(!router_.beginUi(p)){ return ManagerHttpStatus::Denied; }
			if(req.body.size){ return ManagerHttpStatus::Invalid; }
			return ManagerHttpStatus::Ok;
		}
		return router_.dispatch(req,p,now,out,cap,written);
	}
	bool permit(const ManagerHttpPeer& p){ return linkPermit(p) && router_.permit(p,clock()); }
	void responseComplete(std::uint64_t id,bool ok){ router_.responseComplete(id,ok && ready(),clock()); }
	void channelClosed(std::uint64_t id){ router_.channelClosed(id,clock()); }
};
}
