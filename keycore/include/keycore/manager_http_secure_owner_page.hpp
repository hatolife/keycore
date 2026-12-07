#pragma once
#include <keycore/manager_http_owner_ui.hpp>
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 個体信頼確立済みのPortからのみ利用する。Basicページや一般機密操作を登録しない。
template<class Port> class ManagerHttpSecureOwnerPage {
	ManagerAccess& access_;
	Port& port_;
	static bool enrollment(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/owner-enrollment-prepare") || r.path.equals("/api/v1/owner-enrollment-begin") || r.path.equals("/api/v1/owner-enrollment-confirm") || r.path.equals("/api/v1/owner-enrollment-commit") || r.path.equals("/api/v1/owner-enrollment-status") || r.path.equals("/api/v1/owner-enrollment-cancel")); }
	static bool authentication(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/owner-login-begin") || r.path.equals("/api/v1/owner-authenticate") || r.path.equals("/api/v1/owner-logout")); }
	static bool vault(const ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/vault-unlock") || r.path.equals("/api/v1/vault-lock")); }
	static ManagerHttpRoute restrictRoute(ManagerHttpRoute r,bool (*matches)(const ManagerHttpRequest&),const char* const* paths,std::size_t count){
		if(!r.context || !r.matches || !r.dispatch || !r.permit || !r.complete || !r.closed){ return {}; }
		for(std::size_t i=0;i<count;++i){ if(!r.matches({true,{paths[i],std::strlen(paths[i])},{}})){ return {}; } }
		r.matches=matches; return r;
	}
	static ManagerHttpRoute enrollRoute(ManagerHttpRoute r){ const char* paths[]={"/api/v1/owner-enrollment-prepare","/api/v1/owner-enrollment-begin","/api/v1/owner-enrollment-confirm","/api/v1/owner-enrollment-commit","/api/v1/owner-enrollment-status","/api/v1/owner-enrollment-cancel"}; return restrictRoute(r,enrollment,paths,6); }
	static ManagerHttpRoute authRoute(ManagerHttpRoute r){ const char* paths[]={"/api/v1/owner-login-begin","/api/v1/owner-authenticate","/api/v1/owner-logout"}; return restrictRoute(r,authentication,paths,3); }
	static ManagerHttpRoute vaultRoute(ManagerHttpRoute r){ const char* paths[]={"/api/v1/vault-unlock","/api/v1/vault-lock"}; return restrictRoute(r,vault,paths,2); }
	const ManagerHttpRoute routes_[3];
	ManagerHttpRouter<3> router_;
	bool ready(){ return routes_[0].context && routes_[1].context && routes_[2].context && access_.mode()==ManagerMode::Secure && port_.secureReady(); }
	bool allowed(const ManagerHttpPeer& p){ return ready() && p.connection && p.channel && p.usbManagement && p.transport==ManagerTransport::VerifiedHttps && access_.admit(ManagerOperation::OwnerAuthenticate,{p.transport,false,false,false,false,p.generation}); }
public:
	ManagerHttpSecureOwnerPage(ManagerAccess& access,Port& port,ManagerHttpRoute enroll,ManagerHttpRoute auth,ManagerHttpRoute unlock):access_(access),port_(port),routes_{enrollRoute(enroll),authRoute(auth),vaultRoute(unlock)},router_(access,routes_){}
	ManagerHttpSecureOwnerPage(const ManagerHttpSecureOwnerPage&)=delete;
	ManagerHttpSecureOwnerPage& operator=(const ManagerHttpSecureOwnerPage&)=delete;
	std::uint32_t clock(){ return port_.clock(); }
	bool random(std::uint8_t* out,std::size_t size){ return ready() && port_.random(out,size) && ready(); }
	bool render(const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail=nullptr){
		n=0; if(tail){ *tail={}; }
		if(!allowed(p) || !router_.beginUi(p)){ return false; }
		if(ManagerHttpOwnerUi::render(r,access_,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,cap,n,tail)==ManagerUiResult::Ok){ return true; }
		router_.responseComplete(p.connection,false,clock()); return false;
	}
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ n=0; if(!allowed(p)){ return ManagerHttpStatus::Denied; } return router_.dispatch(r,p,now,out,cap,n); }
	bool permit(const ManagerHttpPeer& p){ return allowed(p) && router_.permit(p,clock()); }
	void responseComplete(std::uint64_t id,bool ok){ router_.responseComplete(id,ok && ready(),clock()); }
	void channelClosed(std::uint64_t id){ router_.channelClosed(id,clock()); }
};
}
