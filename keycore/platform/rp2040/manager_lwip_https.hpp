#pragma once
#include <keycore/manager_usb_http.hpp>
#include "manager_lwip_tls_connection.hpp"
namespace keycore {
// 管理専用netifのHTTPS待受と既存HTTP交換を接続する。NO_SYSの単一実行文脈専用。
// Basicと共有する場合は外側の切替処理で一方だけを駆動し、同一Portを同時に駆動しない。
// Serviceは既存clock/random/render/api/permitに加え、信頼済みtrustGeneration/startTls/responseCompleteを提供する。
// 信頼登録の世代は再利用禁止。TLS成立だけで信頼登録とみなさない。応答通知は再入禁止。
template<class Port,class Service,class Tls,class Bio,std::size_t ReadChunk=512,std::uint32_t Timeout=5000> class ManagerLwipHttps {
	static_assert(ReadChunk>0 && ReadChunk<=16384,"invalid TLS read chunk");
	Port& port_;
	Service& service_;
	struct netif& netif_;
	ManagerLwipTlsConnection<Tls,Bio,Timeout> tls_;
	using R=typename ManagerLwipTlsConnection<Tls,Bio,Timeout>::Result;
	struct tcp_pcb* listener_=nullptr;
	ip_addr_t address_{};
	ManagerTlsLinkEpoch epoch_{};
	std::uint32_t usb_=0,trust_=0;
	std::uint64_t id_=0;
	bool online_=false,closed_=false,graceful_=false,ready_=false,prepared_=false,draining_=false;
	template<class S> static auto renderPage(S& s,const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail,int)->decltype(s.render(r,p,csrf,out,cap,n,tail)){ return s.render(r,p,csrf,out,cap,n,tail); }
	template<class S> static bool renderPage(S& s,const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView*,long){ return s.render(r,p,csrf,out,cap,n); }
	ManagerTlsLinkEpoch currentEpoch() const{ return {usb_,port_.secureGeneration(),service_.trustGeneration()}; }
	bool validEpoch() const{ const auto current=currentEpoch(); return online_ && current.valid() && epoch_.matches(current); }
	static void onClosed(void* ctx,bool graceful){ auto& self=*static_cast<ManagerLwipHttps*>(ctx); self.closed_=true; self.graceful_=graceful; }
	// TCP側通知は記録するだけとし、HTTP/サービスの完了通知は外側タスクで実行する。
	void complete(bool delivered){
		const auto id=id_; bool ok=false;
		if(id && delivered && draining_ && validEpoch()){ ok=port_.delivered(id,service_.clock(),[&](const ManagerHttpPeer& p){ return validEpoch() && service_.permit(p) && validEpoch(); }); }
		if(id && !ok){ port_.disconnected(id); }
		id_=0; closed_=graceful_=ready_=prepared_=draining_=false; epoch_={};
		if(id){ service_.responseComplete(id,ok); }
	}
	void abortActive(){ tls_.abort(); complete(false); }
	void closeListener(){ if(listener_){ tcp_close(listener_); listener_=nullptr; } }
	bool startListener(){
		auto* pcb=tcp_new_ip_type(IPADDR_TYPE_V4); if(!pcb){ return false; }
		tcp_bind_netif(pcb,&netif_);
#if defined(SO_REUSE) && SO_REUSE
		// 旧接続のTIME_WAITを維持したまま、同じ管理アドレスで再待受する。
		ip_set_option(pcb,SOF_REUSEADDR);
#endif
		if(tcp_bind(pcb,&address_,443)!=ERR_OK){ tcp_close(pcb); return false; }
		err_t err=ERR_OK; listener_=tcp_listen_with_backlog_and_err(pcb,1,&err);
		if(!listener_){ tcp_close(pcb); return false; }
		tcp_arg(listener_,this); tcp_accept(listener_,onAccept); return true;
	}
	static err_t onAccept(void* ctx,struct tcp_pcb* pcb,err_t err){
		if(!pcb){ return ERR_MEM; }
		auto& self=*static_cast<ManagerLwipHttps*>(ctx); const auto epoch=self.currentEpoch();
		if(err!=ERR_OK || !self.online_ || !epoch.valid() || epoch.trust!=self.trust_ || self.tls_.active() || self.closed_ || self.id_ || ip_current_input_netif()!=&self.netif_ || !ip_addr_cmp(&self.address_,&self.netif_.ip_addr)){ tcp_abort(pcb); return ERR_ABRT; }
		if(!self.tls_.accept(pcb,epoch,self.service_.clock(),[&](Tls& tls,Bio& bio){ return self.service_.startTls(tls,bio,epoch.trust); })){ tcp_abort(pcb); return ERR_ABRT; }
		self.epoch_=epoch; return ERR_OK;
	}
public:
	ManagerLwipHttps(Port& port,Service& service,Tls& tls,struct netif& management):port_(port),service_(service),netif_(management),tls_(tls,management,onClosed,this){}
	ManagerLwipHttps(const ManagerLwipHttps&)=delete;
	ManagerLwipHttps& operator=(const ManagerLwipHttps&)=delete;
	~ManagerLwipHttps(){ stop(); }
	// 共通モード切替時はTCPだけを停止し、共有PortのUSB状態を維持する。
	void deactivate(){ abortActive(); closeListener(); usb_=trust_=0; online_=false; }
	void stop(){ deactivate(); port_.syncLink(0,false); }
	// USB同期と信頼世代の登録を物理モード選択より先に行う。信頼喪失時はRestrictedへ戻す。
	bool sync(std::uint32_t usb,bool usbAvailable){
		const auto trust=service_.trustGeneration();
		const bool available=usb && usbAvailable && netif_is_up(&netif_) && netif_is_link_up(&netif_) && IP_IS_V4(&netif_.ip_addr) && !ip_addr_isany(&netif_.ip_addr);
		const bool changed=online_ && available && (trust_!=trust || !ip_addr_cmp(&address_,&netif_.ip_addr));
		if(!available || usb_!=usb || changed){ abortActive(); closeListener(); }
		if(changed){ port_.invalidateTransport(); }
		usb_=usb; trust_=trust; online_=port_.syncLink(usb,available); address_=netif_.ip_addr;
		if(!online_ || !trust_ || !port_.secureGeneration()){ abortActive(); closeListener(); return online_; }
		if((tls_.active() || closed_) && !validEpoch()){ abortActive(); }
		return listener_ || startListener();
	}
	// TLSとHTTPを一度に一段階ずつ進める。WANT時の送信範囲は既存Portが維持する。
	void poll(std::uint32_t usb,bool usbAvailable){
		if(!sync(usb,usbAvailable)){ return; }
		const auto now=service_.clock(); const bool live=port_.poll(now);
		if(closed_){ complete(graceful_ && live); return; }
		if(!tls_.active()){ return; }
		if(!validEpoch() || (id_ && !live)){ abortActive(); return; }
		if(!id_){
			const auto result=tls_.poll(epoch_,now); if(result!=R::Ready){ if(closed_){ complete(false); } return; }
			if(!validEpoch() || !tls_.authorized(epoch_,service_.clock())){ abortActive(); return; }
			id_=port_.accept(&netif_,usb_,ManagerTransport::VerifiedHttps,service_.clock()); if(!id_){ abortActive(); } return;
		}
		if(!ready_){
			std::uint8_t bytes[ReadChunk]{}; std::size_t count=0; const auto result=tls_.read(epoch_,now,bytes,sizeof(bytes),count);
			bool ok=result==R::Pending && !count;
			if(result==R::Ready && count && count<=sizeof(bytes) && validEpoch()){
				const auto parsed=port_.receive(id_,service_.clock(),reinterpret_cast<const char*>(bytes),count); ready_=parsed==ManagerHttpResult::Ok; ok=ready_ || parsed==ManagerHttpResult::Incomplete;
			}
			volatile std::uint8_t* wipe=bytes; for(std::size_t i=0;i<sizeof(bytes);++i){ wipe[i]=0; }
			if(!ok){ abortActive(); } return;
		}
		if(!prepared_){
			prepared_=port_.prepare(id_,[&](){ return service_.clock(); },[&](std::uint8_t* p,std::size_t n){ return service_.random(p,n); },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail){ return renderPage(service_,r,p,csrf,out,cap,n,tail,0); },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t time,std::uint8_t* out,std::size_t cap,std::size_t& n){ return service_.api(r,p,time,out,cap,n); });
			if(!prepared_ || !validEpoch()){ abortActive(); return; }
		}
		const auto sent=port_.send(id_,service_.clock(),[&](const ManagerHttpPeer& p){ return validEpoch() && service_.permit(p) && validEpoch(); },[&](const char* p,std::size_t n)->std::size_t{
			if(!validEpoch()){ return SIZE_MAX; }
			std::size_t count=0; const auto result=tls_.write(epoch_,service_.clock(),reinterpret_cast<const std::uint8_t*>(p),n,count);
			if(result==R::Pending && !count){ return 0; } if(result==R::Ready && count && count<=n){ return count; } return SIZE_MAX;
		});
		if(sent==ManagerUsbSendResult::Closed || !validEpoch()){ abortActive(); return; }
		if(sent==ManagerUsbSendResult::AwaitDelivery){
			draining_=true; tls_.shutdown(epoch_,service_.clock()); if(closed_){ complete(graceful_); }
		}
	}
};
}
