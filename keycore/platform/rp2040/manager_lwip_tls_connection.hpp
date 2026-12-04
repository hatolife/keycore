#pragma once
#include "manager_lwip_tls_bio.hpp"
#include "manager_tls_link.hpp"
#include <lwip/netif.h>
namespace keycore {
// 単一TCPの所有とTLSの寿命を合成する。NO_SYSの単一実行文脈でのみ使用する。
// リスナー・USB同期・個体信頼登録・HTTP処理は外側の責務。終了通知は再入してはならない。
template<class Tls,class Bio,std::uint32_t Timeout=5000> class ManagerLwipTlsConnection {
	using Closed=void(*)(void*,bool);
	Tls& tls_;
	Bio bio_;
	ManagerTlsLink<Tls,Timeout> link_;
	struct netif& netif_;
	const Closed closed_;
	void* const context_;
	struct tcp_pcb* pcb_=nullptr;
	const struct pbuf* refused_=nullptr;
	enum class State : std::uint8_t { Idle, Handshake, Open, Closing, Drain } state_=State::Idle;
	std::uint32_t closing_=0;
	void reset(){ link_.stop(); bio_.detach(); pcb_=nullptr; refused_=nullptr; state_=State::Idle; closing_=0; }
	bool finish(bool graceful){
		auto* pcb=pcb_; if(!pcb){ return false; }
		tcp_arg(pcb,nullptr); tcp_recv(pcb,nullptr); tcp_sent(pcb,nullptr); tcp_err(pcb,nullptr);
		reset(); if(!graceful || tcp_close(pcb)!=ERR_OK){ tcp_abort(pcb); graceful=false; }
		closed_(context_,graceful); return graceful;
	}
	static err_t onReceive(void* ctx,struct tcp_pcb* pcb,struct pbuf* p,err_t err){
		auto& self=*static_cast<ManagerLwipTlsConnection*>(ctx);
		if(pcb!=self.pcb_){ if(p){ pbuf_free(p); } tcp_abort(pcb); return ERR_ABRT; }
		const auto* ingress=ip_current_input_netif();
		// lwIPのタイマーによる再配送は直前に拒否した同一pbufに限って許可する。
		const bool trusted=ingress==&self.netif_ || (!ingress && p && p==self.refused_);
		if(err==ERR_OK && trusted && !p && self.state_==State::Drain){ return ERR_OK; }
		if(!p || err!=ERR_OK || !trusted || self.state_==State::Drain || (self.refused_ && p!=self.refused_)){ if(p){ pbuf_free(p); } self.finish(false); return ERR_ABRT; }
		const auto result=self.bio_.receive(p); if(result==ERR_MEM){ self.refused_=p; return ERR_MEM; }
		self.refused_=nullptr;
		pbuf_free(p); if(result!=ERR_OK){ self.finish(false); return ERR_ABRT; } return ERR_OK;
	}
	static err_t onSent(void* ctx,struct tcp_pcb* pcb,u16_t len){
		auto& self=*static_cast<ManagerLwipTlsConnection*>(ctx);
		if(pcb!=self.pcb_){ tcp_abort(pcb); return ERR_ABRT; }
		if(!self.bio_.acknowledge(len)){ self.finish(false); return ERR_ABRT; } return ERR_OK;
	}
	// errコールバック時点ではPCBは解放済みである。
	static void onError(void* ctx,err_t){ auto& self=*static_cast<ManagerLwipTlsConnection*>(ctx); if(self.pcb_){ self.reset(); self.closed_(self.context_,false); } }
	bool flush(){ const auto result=tcp_output(pcb_); return result==ERR_OK || result==ERR_MEM; }
	bool valid(const ManagerTlsLinkEpoch& epoch,std::uint32_t now){
		if(!pcb_){ return false; }
		if(!bio_.live() || !link_.live(epoch,now) || !netif_is_up(&netif_) || !netif_is_link_up(&netif_)){ finish(false); return false; } return true;
	}
public:
	using Result=typename ManagerTlsLink<Tls,Timeout>::Result;
	ManagerLwipTlsConnection(Tls& tls,struct netif& netif,Closed closed,void* context):tls_(tls),link_(tls),netif_(netif),closed_(closed),context_(context){}
	ManagerLwipTlsConnection(const ManagerLwipTlsConnection&)=delete;
	ManagerLwipTlsConnection& operator=(const ManagerLwipTlsConnection&)=delete;
	~ManagerLwipTlsConnection(){ abort(); }
	bool active() const{ return pcb_!=nullptr; }
	void abort(){ if(pcb_){ finish(false); } }
	// 失敗時のPCBは呼出し側がabortする。成功時のみ所有権を引き受ける。
	template<class Start> bool accept(struct tcp_pcb* pcb,const ManagerTlsLinkEpoch& epoch,std::uint32_t now,Start start){
		if(pcb_ || !pcb || !closed_ || !epoch.valid() || ip_current_input_netif()!=&netif_ || !netif_is_up(&netif_) || !netif_is_link_up(&netif_)){ return false; }
		if(!bio_.attach(pcb)){ return false; }
		if(!link_.begin(epoch,now,[&](Tls& tls){ return start(tls,bio_); })){ bio_.detach(); return false; }
		pcb_=pcb; state_=State::Handshake; tcp_arg(pcb,this); tcp_recv(pcb,onReceive); tcp_sent(pcb,onSent); tcp_err(pcb,onError); return true;
	}
	Result poll(const ManagerTlsLinkEpoch& epoch,std::uint32_t now){
		if(!valid(epoch,now)){ return Result::Failed; }
		if(state_==State::Closing || state_==State::Drain){ return shutdown(epoch,now); }
		const auto result=link_.poll(epoch,now); if(result==Result::Ready){ state_=State::Open; }
		if((result!=Result::Pending && result!=Result::Ready) || !flush()){ finish(false); return Result::Failed; } return result;
	}
	bool authorized(const ManagerTlsLinkEpoch& epoch,std::uint32_t now){
		if(!valid(epoch,now) || state_!=State::Open){ return false; }
		if(!link_.authorized(epoch,now)){ finish(false); return false; } return true;
	}
	Result read(const ManagerTlsLinkEpoch& epoch,std::uint32_t now,std::uint8_t* data,std::size_t capacity,std::size_t& count){
		count=0; if(!authorized(epoch,now)){ abort(); return Result::Failed; }
		const auto result=tls_.read(data,capacity,count); if((result!=Result::Pending && result!=Result::Ready) || !flush()){ count=0; finish(false); return Result::Failed; } return result;
	}
	Result write(const ManagerTlsLinkEpoch& epoch,std::uint32_t now,const std::uint8_t* data,std::size_t size,std::size_t& count){
		count=0; if(!authorized(epoch,now)){ abort(); return Result::Failed; }
		const auto result=tls_.write(data,size,count); if((result!=Result::Pending && result!=Result::Ready) || !flush()){ count=0; finish(false); return Result::Failed; } return result;
	}
	// 平文の応答送信後に呼ぶ。close_notifyを含む全暗号文ACKとTCP close成功だけを正常配送とする。
	Result shutdown(const ManagerTlsLinkEpoch& epoch,std::uint32_t now){
		if(!valid(epoch,now)){ return Result::Failed; }
		if(state_==State::Open){ state_=State::Closing; closing_=now; }
		if((state_!=State::Closing && state_!=State::Drain) || now-closing_>=Timeout){ finish(false); return Result::Failed; }
		if(state_==State::Closing){
			const auto result=tls_.shutdown(); if(result==Result::Closed){ state_=State::Drain; }else if(result!=Result::Pending){ finish(false); return Result::Failed; }
		}
		if(!flush()){ finish(false); return Result::Failed; }
		if(state_==State::Drain && bio_.drained()){ if(finish(true)){ return Result::Closed; } return Result::Failed; } return Result::Pending;
	}
};
}
