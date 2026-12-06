#pragma once
#include <keycore/manager_http_configuration_ui.hpp>
#include <keycore/manager_http_router.hpp>
#include <initializer_list>
namespace keycore {
// RAM設定編集の明示的な評価構成。Flash保存・再認証・機密APIは登録しない。
// Portと設定サービスは本インスタンスより長寿命とし、物理承認と設定処理を直列化する。
template<class Port> class ManagerHttpBasicConfigurationPage {
	ManagerAccess& access_;
	Port& port_;
	static bool configuration(const ManagerHttpRequest& req){
		return req.post && (req.path.equals("/api/v1/configuration") || req.path.equals("/api/v1/configuration-prepare-edit") || req.path.equals("/api/v1/configuration-commit") || req.path.equals("/api/v1/configuration-cancel"));
	}
	static ManagerHttpRoute restrictRoute(ManagerHttpRoute route){
		if(!route.context || !route.matches || !route.dispatch || !route.permit || !route.complete || !route.closed){ return {}; }
		for(const auto* path:{"/api/v1/configuration","/api/v1/configuration-prepare-edit","/api/v1/configuration-commit","/api/v1/configuration-cancel"}){
			if(!route.matches({true,{path,std::strlen(path)}, {}})){ return {}; }
		}
		route.matches=configuration; return route;
	}
	const ManagerHttpRoute routes_[1];
	ManagerHttpRouter<1> router_;
	bool ready(){ return routes_[0].context && port_.ready() && access_.mode()==ManagerMode::Basic; }
	bool linkPermit(const ManagerHttpPeer& p){ return ready() && p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::Http && access_.admit(ManagerOperation::PublicInfo,{p.transport,false,false,false,false,p.generation}); }
public:
	ManagerHttpBasicConfigurationPage(ManagerAccess& access,Port& port,ManagerHttpRoute config):access_(access),port_(port),routes_{restrictRoute(config)},router_(access,routes_){}
	ManagerHttpBasicConfigurationPage(const ManagerHttpBasicConfigurationPage&)=delete;
	ManagerHttpBasicConfigurationPage& operator=(const ManagerHttpBasicConfigurationPage&)=delete;
	std::uint32_t clock(){ return port_.clock(); }
	bool random(std::uint8_t* out,std::size_t size){ return ready() && port_.random(out,size); }
	bool render(const ManagerHttpRequest& req,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& written){
		written=0;
		if(!linkPermit(p) || !router_.beginUi(p)){ return false; }
		if(ManagerHttpConfigurationUi::render(req,access_,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,cap,written)==ManagerUiResult::Ok){ return true; }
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
