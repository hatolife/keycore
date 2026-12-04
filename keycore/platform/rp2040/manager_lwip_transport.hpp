#pragma once
#include "manager_lwip_basic.hpp"
#include "manager_lwip_https.hpp"
namespace keycore {
// Basic/HTTPSの一方だけが単一ManagerUsbHttpを駆動する。物理モード選択とUSB同期は外側から行う。
// ServiceはHTTPSと同じ契約を満たし、responseCompleteは両経路で一度だけ通知される。
template<class Port,class Service,class Tls,class Bio,std::size_t ReadChunk=512,std::uint32_t Timeout=5000> class ManagerLwipTransport {
	Port& port_;
	Service& service_;
	struct netif& netif_;
	ManagerLwipBasic<Port,Service> basic_;
	ManagerLwipHttps<Port,Service,Tls,Bio,ReadChunk,Timeout> https_;
	ip_addr_t address_{};
	std::uint32_t usb_=0,trust_=0;
	bool online_=false;
	enum class Route : std::uint8_t { None, Basic, Https } route_=Route::None;
	void switchRoute(Route next){
		if(route_==next){ return; }
		if(route_==Route::Basic){ basic_.deactivate(); }
		if(route_==Route::Https){ https_.deactivate(); }
		route_=next;
	}
public:
	ManagerLwipTransport(Port& port,Service& service,Tls& tls,struct netif& management):port_(port),service_(service),netif_(management),basic_(port,service,management,[](void* ctx,std::uint64_t id,bool ok){ static_cast<Service*>(ctx)->responseComplete(id,ok); },&service),https_(port,service,tls,management){}
	ManagerLwipTransport(const ManagerLwipTransport&)=delete;
	ManagerLwipTransport& operator=(const ManagerLwipTransport&)=delete;
	~ManagerLwipTransport(){ stop(); }
	void stop(){ switchRoute(Route::None); port_.syncLink(0,false); usb_=trust_=0; online_=false; }
	// 変更時は旧待受・TCP・論理チャネルを閉じる。新経路に自動降格せず、物理操作による再選択を要求する。
	bool sync(std::uint32_t usb,bool usbAvailable){
		const auto trust=service_.trustGeneration();
		const bool available=usb && usbAvailable && netif_is_up(&netif_) && netif_is_link_up(&netif_) && IP_IS_V4(&netif_.ip_addr) && !ip_addr_isany(&netif_.ip_addr);
		const bool changed=online_ && available && (trust_!=trust || !ip_addr_cmp(&address_,&netif_.ip_addr));
		if(!available || usb_!=usb || changed){ switchRoute(Route::None); }
		if(changed){ port_.invalidateTransport(); }
		usb_=usb; trust_=trust; address_=netif_.ip_addr; online_=port_.syncLink(usb,available);
		if(!online_){ switchRoute(Route::None); return false; }
		if(port_.httpAllowed()){ switchRoute(Route::Basic); return basic_.sync(usb,true); }
		if(trust_ && port_.secureGeneration()){ switchRoute(Route::Https); return https_.sync(usb,true); }
		switchRoute(Route::None); port_.poll(service_.clock()); return true;
	}
	void poll(std::uint32_t usb,bool usbAvailable){
		if(!sync(usb,usbAvailable)){ return; }
		if(route_==Route::Basic){ basic_.poll(usb,true); }
		if(route_==Route::Https){ https_.poll(usb,true); }
	}
};
}
