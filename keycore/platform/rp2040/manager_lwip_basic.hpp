#pragma once
#include <keycore/manager_usb_http.hpp>
#include <lwip/tcp.h>
#include <lwip/netif.h>
namespace keycore {
// lwIP raw APIのBasic専用ポート。NO_SYSの単一実行文脈でpollとlwIPコールバックを直列実行する。
// netifの作成・DHCP・USBイベントは外側が担当する。Secure/TLSや上流RESTへの切替は行わない。
// Port/Service/netifは本オブジェクトより長寿命とする。Serviceはclock/random/render/api/permitを提供する。
template<class Port,class Service> class ManagerLwipBasic {
	using Complete=void(*)(void*,std::uint64_t,bool);
	Port& port_;
	Service& service_;
	struct netif& netif_;
	const Complete complete_;
	void* const context_;
	struct tcp_pcb* listener_=nullptr;
	struct tcp_pcb* active_=nullptr;
	ip_addr_t address_{};
	std::uint32_t generation_=0;
	std::uint64_t connection_=0,failed_=0;
	std::size_t unacked_=0;
	bool online_=false,ready_=false,prepared_=false;
	// 固定数値のみを保持し、要求内容やCSRF値は記録しない。
	unsigned event_=0,accepted_=0,delivered_=0,fin_=0;
	// 従来の連続応答サービスとFlash分割応答サービスの両方を維持する。
	template<class S> static auto renderPage(S& s,const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail,int)->decltype(s.render(r,p,csrf,out,cap,n,tail)){ return s.render(r,p,csrf,out,cap,n,tail); }
	template<class S> static bool renderPage(S& s,const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView*,long){ return s.render(r,p,csrf,out,cap,n); }
	void clear(){ active_=nullptr; connection_=0; unacked_=0; ready_=prepared_=false; }
	// TCPコールバック内の終了通知は外側タスクまで保留する。
	void fail(std::uint64_t id){ if(id){ port_.disconnected(id); if(complete_){ failed_=id; } } }
	void notifyFailure(){ const auto id=failed_; failed_=0; if(id){ complete_(context_,id,false); } }
	bool closeTcp(bool graceful){
		auto* pcb=active_; clear(); if(!pcb){ return false; }
		tcp_arg(pcb,nullptr); tcp_recv(pcb,nullptr); tcp_sent(pcb,nullptr); tcp_err(pcb,nullptr);
		if(graceful && tcp_close(pcb)==ERR_OK){ return true; } tcp_abort(pcb); return false;
	}
	void abortActive(){ const auto id=connection_; closeTcp(false); fail(id); }
	template<class Permit> void finishActive(Permit permit){
		const auto id=connection_; const bool ok=closeTcp(true) && port_.delivered(id,service_.clock(),permit);
		if(!ok){ event_=11; port_.disconnected(id); }else{ event_=10; ++delivered_; } if(complete_){ complete_(context_,id,ok); }
	}
	void closeListener(){ if(listener_){ tcp_close(listener_); listener_=nullptr; } }
	bool startListener(){
		auto* pcb=tcp_new_ip_type(IPADDR_TYPE_V4); if(!pcb){ return false; }
		tcp_bind_netif(pcb,&netif_);
#if defined(SO_REUSE) && SO_REUSE
		// 旧接続のTIME_WAITを維持したまま、同じ管理アドレスで再待受する。
		ip_set_option(pcb,SOF_REUSEADDR);
#endif
		if(tcp_bind(pcb,&address_,80)!=ERR_OK){ tcp_close(pcb); return false; }
		err_t err=ERR_OK; listener_=tcp_listen_with_backlog_and_err(pcb,1,&err);
		if(!listener_){ tcp_close(pcb); return false; }
		tcp_arg(listener_,this); tcp_accept(listener_,onAccept); return true;
	}
	static err_t onAccept(void* ctx,struct tcp_pcb* pcb,err_t err){
		if(!pcb){ return ERR_MEM; }
		auto& self=*static_cast<ManagerLwipBasic*>(ctx);
		if(err!=ERR_OK || !self.online_ || self.active_ || self.failed_ || ip_current_input_netif()!=&self.netif_ || !ip_addr_cmp(&self.address_,&self.netif_.ip_addr)){ self.event_=1; tcp_abort(pcb); return ERR_ABRT; }
		const auto id=self.port_.accept(ip_current_input_netif(),self.generation_,ManagerTransport::Http,self.service_.clock());
		if(!id){ self.event_=2; tcp_abort(pcb); return ERR_ABRT; }
		self.active_=pcb; self.connection_=id; self.event_=3; ++self.accepted_;
		tcp_arg(pcb,&self); tcp_recv(pcb,onReceive); tcp_sent(pcb,onSent); tcp_err(pcb,onError); return ERR_OK;
	}
	static err_t onReceive(void* ctx,struct tcp_pcb* pcb,struct pbuf* p,err_t err){
		auto& self=*static_cast<ManagerLwipBasic*>(ctx);
		if(pcb!=self.active_){ if(p){ pbuf_free(p); } tcp_abort(pcb); return ERR_ABRT; }
		// FINは受信方向だけの正常終了。完全な要求を受信済みなら応答とACK確認を継続する。
		if(!p && err==ERR_OK && ip_current_input_netif()==&self.netif_ && self.ready_){ ++self.fin_; return ERR_OK; }
		self.event_=p?4u:12u;
		bool ok=p && err==ERR_OK && ip_current_input_netif()==&self.netif_ && !self.ready_;
		const std::size_t total=p?p->tot_len:0; std::size_t used=0;
		for(auto* q=p;ok && q;q=q->next){
			if(!q->payload || !q->len || q->len>total-used || self.ready_){ ok=false; break; }
			const auto result=self.port_.receive(self.connection_,self.service_.clock(),static_cast<const char*>(q->payload),q->len);
			used+=q->len;
			self.ready_=result==ManagerHttpResult::Ok;
			ok=self.ready_ || result==ManagerHttpResult::Incomplete;
			if(self.ready_){ self.event_=7; }
			else if(result==ManagerHttpResult::TooLarge){ self.event_=5; }
			else if(result==ManagerHttpResult::Forbidden){ self.event_=6; }
		}
		if(p){ pbuf_free(p); }
		if(!ok || !total || used!=total){ self.abortActive(); return ERR_ABRT; }
		tcp_recved(pcb,static_cast<u16_t>(total)); return ERR_OK;
	}
	static err_t onSent(void* ctx,struct tcp_pcb* pcb,u16_t len){
		auto& self=*static_cast<ManagerLwipBasic*>(ctx);
		if(pcb!=self.active_){ tcp_abort(pcb); return ERR_ABRT; }
		if(len>self.unacked_){ self.event_=15; self.abortActive(); return ERR_ABRT; }
		self.unacked_-=len; return ERR_OK;
	}
	// errコールバック時点でPCBは解放済みなので参照しない。
	static void onError(void* ctx,err_t){ auto& self=*static_cast<ManagerLwipBasic*>(ctx); const auto id=self.connection_; self.event_=13; self.clear(); self.fail(id); }
public:
	ManagerLwipBasic(Port& port,Service& service,struct netif& management,Complete complete=nullptr,void* context=nullptr):port_(port),service_(service),netif_(management),complete_(complete),context_(context){}
	ManagerLwipBasic(const ManagerLwipBasic&)=delete;
	ManagerLwipBasic& operator=(const ManagerLwipBasic&)=delete;
	~ManagerLwipBasic(){ stop(); }
	bool listening() const{ return listener_!=nullptr; }
	unsigned diagnosticEvent() const{ return event_; }
	unsigned diagnosticAccepted() const{ return accepted_; }
	unsigned diagnosticDelivered() const{ return delivered_; }
	unsigned diagnosticFin() const{ return fin_; }
	// 共通モード切替時はTCPだけを停止し、共有PortのUSB状態を維持する。
	void deactivate(){ abortActive(); closeListener(); notifyFailure(); generation_=0; online_=false; }
	void stop(){ deactivate(); port_.syncLink(0,false); }
	// USB世代・リンク・アドレスを同期する。管理モードの選択より先に同期する。
	bool sync(std::uint32_t generation,bool usbAvailable){
		notifyFailure();
		const bool available=generation && usbAvailable && netif_is_up(&netif_) && netif_is_link_up(&netif_) && IP_IS_V4(&netif_.ip_addr) && !ip_addr_isany(&netif_.ip_addr);
		const bool changed=online_ && available && !ip_addr_cmp(&address_,&netif_.ip_addr);
		if(!available || generation_!=generation || changed){ abortActive(); closeListener(); notifyFailure(); }
		if(changed){ port_.invalidateTransport(); }
		generation_=generation; online_=available && port_.syncLink(generation,available);
		if(!available){ port_.syncLink(generation,false); }
		if(!online_){ abortActive(); closeListener(); notifyFailure(); return false; }
		address_=netif_.ip_addr;
		// Basic HTTP以外では待受PCB自体を閉じ、論理チャネルの失効処理は継続する。
		if(!port_.httpAllowed()){ abortActive(); closeListener(); notifyFailure(); return true; }
		return listener_ || startListener();
	}
	// lwIP入力コールバックではサービス処理を行わず、外側タスクで最大1チャンクずつ処理する。
	void poll(std::uint32_t generation,bool usbAvailable){
		if(!sync(generation,usbAvailable)){ return; }
		const auto now=service_.clock(); const bool live=port_.poll(now);
		if(!active_){ return; }
		if(!live){ event_=14; abortActive(); notifyFailure(); return; }
		if(!ready_){ return; }
		if(!prepared_){
			prepared_=port_.prepare(connection_,[&](){ return service_.clock(); },[&](std::uint8_t* p,std::size_t n){ return service_.random(p,n); },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail){ return renderPage(service_,r,p,csrf,out,cap,n,tail,0); },[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t time,std::uint8_t* out,std::size_t cap,std::size_t& n){ return service_.api(r,p,time,out,cap,n); });
			if(!prepared_){ event_=8; abortActive(); notifyFailure(); return; }
		}
		auto permit=[&](const ManagerHttpPeer& p){ return service_.permit(p); };
		const auto result=port_.send(connection_,service_.clock(),permit,[&](const char* p,std::size_t n)->std::size_t{
			const auto available=static_cast<std::size_t>(tcp_sndbuf(active_)); if(n>available){ n=available; } if(!n){ return 0; }
			const auto err=tcp_write(active_,p,static_cast<u16_t>(n),TCP_WRITE_FLAG_COPY);
			if(err==ERR_MEM){ return 0; } if(err!=ERR_OK){ return SIZE_MAX; }
			unacked_+=n; return n;
		});
		if(result==ManagerUsbSendResult::Closed){ event_=9; abortActive(); notifyFailure(); return; }
		if(result==ManagerUsbSendResult::AwaitDelivery && !unacked_){ finishActive(permit); return; }
		const auto err=tcp_output(active_); if(err!=ERR_OK && err!=ERR_MEM){ event_=9; abortActive(); notifyFailure(); }
	}
};
}
