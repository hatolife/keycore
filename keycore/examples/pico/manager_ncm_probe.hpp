#pragma once
#include <lwip/tcp.h>
#include <lwip/netif.h>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <cstdio>
#if !defined(KEYCORE_MANAGER_NCM_AUTO_START) && !defined(KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC)
#error Diagnostic HTTP must not be included in normal firmware
#endif
namespace keycore {
// 明示診断版の固定応答専用。Managerの認可・秘密・設定データには接続しない。
struct ManagerNcmProbeDetails {
	unsigned event=0,accepted=0,delivered=0,fin=0;
	unsigned gpio=0,raw=0,stable=0,eligible=0,edges=0,lowMs=0,gapMs=0,heldGapMs=0,blocked=0,fired=0,selected=0;
};
class ManagerNcmProbe {
	using Status=unsigned(*)(void*);
	struct netif& net_;
	Status status_;
	using Details=ManagerNcmProbeDetails(*)(void*);
	Details details_;
	void* context_;
	struct tcp_pcb* listener_=nullptr;
	struct tcp_pcb* active_=nullptr;
	std::uint32_t generation_=0,now_=0,opened_=0;
	std::size_t used_=0;
	char request_[1024]{};
	void clear(){ active_=nullptr; used_=0; }
	void abortActive(){
		auto* pcb=active_; clear(); if(!pcb){ return; }
		tcp_arg(pcb,nullptr); tcp_recv(pcb,nullptr); tcp_err(pcb,nullptr); tcp_abort(pcb);
	}
	void stop(){
		abortActive();
		if(listener_){ auto* pcb=listener_; listener_=nullptr; tcp_close(pcb); }
	}
	static void error(void* ctx,err_t){ static_cast<ManagerNcmProbe*>(ctx)->clear(); }
	static err_t accept(void* ctx,struct tcp_pcb* pcb,err_t err){
		auto& s=*static_cast<ManagerNcmProbe*>(ctx);
		if(!pcb){ return ERR_MEM; }
		if(err!=ERR_OK || s.active_ || !s.listener_ || ip_current_input_netif()!=&s.net_){ tcp_abort(pcb); return ERR_ABRT; }
		s.active_=pcb; s.opened_=s.now_; s.used_=0;
		tcp_arg(pcb,&s); tcp_recv(pcb,receive); tcp_err(pcb,error); return ERR_OK;
	}
	static err_t receive(void* ctx,struct tcp_pcb* pcb,struct pbuf* p,err_t err){
		auto& s=*static_cast<ManagerNcmProbe*>(ctx);
		if(pcb!=s.active_){ if(p){ pbuf_free(p); } tcp_abort(pcb); return ERR_ABRT; }
		bool ok=p && err==ERR_OK && ip_current_input_netif()==&s.net_ && p->tot_len && p->tot_len<sizeof(s.request_)-s.used_;
		const std::size_t total=p?p->tot_len:0; std::size_t copied=0;
		for(auto* q=p;ok && q;q=q->next){
			if(!q->payload || !q->len || q->len>total-copied){ ok=false; break; }
			std::memcpy(s.request_+s.used_+copied,q->payload,q->len); copied+=q->len;
		}
		if(p){ pbuf_free(p); }
		if(!ok || copied!=total || std::memchr(s.request_+s.used_,0,copied)){ s.abortActive(); return ERR_ABRT; }
		s.used_+=copied; s.request_[s.used_]=0; tcp_recved(pcb,static_cast<u16_t>(total));
		const auto* end=std::strstr(s.request_,"\r\n\r\n");
		if(!end){ return ERR_OK; }
		if(end+4!=s.request_+s.used_ || (std::strncmp(s.request_,"GET / HTTP/1.1\r\n",16)!=0 && std::strncmp(s.request_,"GET / HTTP/1.0\r\n",16)!=0)){ s.abortActive(); return ERR_ABRT; }
		const auto d=s.details_?s.details_(s.context_):ManagerNcmProbeDetails{};
		char body[384]; const int n=std::snprintf(body,sizeof(body),"KeyCore NCM diagnostic\nstatus=%u\nhttp_event=%u\naccepted=%u\ndelivered=%u\npeer_fin=%u\ngpio=%u\nraw=%u\nstable=%u\neligible=%u\nedges=%u\nmax_low_ms=%u\nmax_gap_ms=%u\nmax_held_gap_ms=%u\nblocked_samples=%u\nfired=%u\nselected=%u\n",s.status_(s.context_),d.event,d.accepted,d.delivered,d.fin,d.gpio,d.raw,d.stable,d.eligible,d.edges,d.lowMs,d.gapMs,d.heldGapMs,d.blocked,d.fired,d.selected);
		if(n<=0 || static_cast<std::size_t>(n)>=sizeof(body)){ s.abortActive(); return ERR_ABRT; }
		char response[576]; const int size=std::snprintf(response,sizeof(response),"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: %d\r\n\r\n%s",n,body);
		if(n<=0 || static_cast<std::size_t>(n)>=sizeof(body) || size<=0 || static_cast<std::size_t>(size)>=sizeof(response) || tcp_write(pcb,response,static_cast<u16_t>(size),TCP_WRITE_FLAG_COPY)!=ERR_OK){ s.abortActive(); return ERR_ABRT; }
		s.clear(); tcp_arg(pcb,nullptr); tcp_recv(pcb,nullptr); tcp_err(pcb,nullptr);
		if(tcp_close(pcb)!=ERR_OK){ tcp_abort(pcb); return ERR_ABRT; }
		return ERR_OK;
	}
public:
	ManagerNcmProbe(struct netif& net,Status status,void* ctx,Details details=nullptr):net_(net),status_(status),details_(details),context_(ctx){}
	ManagerNcmProbe(const ManagerNcmProbe&)=delete;
	ManagerNcmProbe& operator=(const ManagerNcmProbe&)=delete;
	~ManagerNcmProbe(){ stop(); }
	void poll(std::uint32_t generation,bool ready,std::uint32_t now){
		now_=now;
		if(!ready || !generation || generation!=generation_ || !netif_is_up(&net_) || !netif_is_link_up(&net_)){ stop(); generation_=generation; }
		if(!ready || !generation || !netif_is_up(&net_) || !netif_is_link_up(&net_)){ return; }
		if(active_ && now-opened_>=5000u){ abortActive(); }
		if(listener_){ return; }
		auto* pcb=tcp_new_ip_type(IPADDR_TYPE_V4); if(!pcb){ return; }
		tcp_bind_netif(pcb,&net_);
#if defined(SO_REUSE) && SO_REUSE
		ip_set_option(pcb,SOF_REUSEADDR);
#endif
		if(tcp_bind(pcb,&net_.ip_addr,8080)!=ERR_OK){ tcp_close(pcb); return; }
		err_t err=ERR_OK; listener_=tcp_listen_with_backlog_and_err(pcb,1,&err);
		if(!listener_){ tcp_close(pcb); return; }
		tcp_arg(listener_,this); tcp_accept(listener_,accept);
	}
};
}
