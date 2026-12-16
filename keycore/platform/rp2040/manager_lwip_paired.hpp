#pragma once
#include "manager_lwip_tls_connection.hpp"
#include "manager_client_exchange.hpp"
namespace keycore {
// Paired専用待受。通常のManagerLwipTransportと同時駆動しない。単一実行文脈専用とする。
// Serviceは個体信頼・信頼済み時刻・CA・保護登録・明示解除・CSRF発行の実装を提供する。
// openは検証済み接続に独立した承認を結合できる場合だけ許可する。コールバックは非再入とする。
template<class Service,class Tls,class Bio,std::size_t Slots,std::size_t ReadChunk=256> class ManagerLwipPaired {
	static_assert(ReadChunk>0 && ReadChunk<=16384,"invalid TLS read chunk");
	using Connection=ManagerLwipTlsConnection<Tls,Bio>;
	using R=typename Connection::Result;
	using Image=typename ManagerClientRegistry<Slots>::Image;
	ManagerAccess& access_; Service& service_; Tls& tls_; struct netif& netif_;
	Connection connection_;
	ManagerClientExchange<Slots> exchange_;
	struct tcp_pcb* listener_=nullptr;
	ip_addr_t address_{};
	ManagerTlsLinkEpoch epoch_{},observed_{};
	ManagerClientPeer peer_{};
	std::uint32_t usb_=0,time_=0;
	std::uint64_t serial_=0;
	bool online_=false,closed_=false,graceful_=false,ready_=false,prepared_=false;
	ManagerTlsLinkEpoch current() const{ return {usb_,access_.generation(),service_.trustGeneration()}; }
	bool validTime() const{ return time_ && time_==service_.timeGeneration(); }
	bool validEpoch() const{ return online_ && validTime() && access_.mode()==ManagerMode::Paired && epoch_.valid() && epoch_.matches(current()) && ip_addr_cmp(&address_,&netif_.ip_addr); }
	bool live(const ManagerClientPeer& p){ return validEpoch() && p.channel && p.channel==peer_.channel && p.generation==peer_.generation && p.fingerprint==peer_.fingerprint && p.transport==ManagerTransport::PairedEncrypted && (connection_.active() || (closed_ && graceful_)) && (!tls_.established() || tls_.pairedCurrent()) && service_.live(p); }
	static void closed(void* ctx,bool graceful){ auto& self=*static_cast<ManagerLwipPaired*>(ctx); self.closed_=true; self.graceful_=graceful; }
	void finish(bool delivered){
		const auto p=peer_;
		const bool ok=p.channel && exchange_.complete(delivered,[&](){ return service_.clock(); },[&](const ManagerClientPeer& candidate){ return live(candidate); },[&](Image& image){ return service_.load(image); },[&](const ManagerClientPeer& candidate,ManagerClientResource kind,std::uint64_t record){ return service_.lease(candidate,kind,record); });
		exchange_.close(); peer_={}; epoch_={}; closed_=graceful_=ready_=prepared_=false;
		if(p.channel){ service_.closed(p,ok); }
	}
	void abort(){ connection_.abort(); finish(false); }
	void closeListener(){ if(listener_){ tcp_close(listener_); listener_=nullptr; } }
	bool listen(){
		auto* pcb=tcp_new_ip_type(IPADDR_TYPE_V4); if(!pcb){ return false; }
		tcp_bind_netif(pcb,&netif_);
#if defined(SO_REUSE) && SO_REUSE
		ip_set_option(pcb,SOF_REUSEADDR);
#endif
		if(tcp_bind(pcb,&address_,443)!=ERR_OK){ tcp_close(pcb); return false; }
		err_t error=ERR_OK; listener_=tcp_listen_with_backlog_and_err(pcb,1,&error);
		if(!listener_){ tcp_close(pcb); return false; }
		tcp_arg(listener_,this); tcp_accept(listener_,accept); return true;
	}
	static err_t accept(void* ctx,struct tcp_pcb* pcb,err_t error){
		if(!pcb){ return ERR_MEM; }
		auto& self=*static_cast<ManagerLwipPaired*>(ctx); const auto epoch=self.current();
		if(error!=ERR_OK || !self.online_ || !self.validTime() || self.access_.mode()!=ManagerMode::Paired || !epoch.valid() || !epoch.matches(self.observed_) || self.connection_.active() || self.closed_ || self.peer_.channel || ip_current_input_netif()!=&self.netif_ || !ip_addr_cmp(&self.address_,&self.netif_.ip_addr)){ tcp_abort(pcb); return ERR_ABRT; }
		if(!self.connection_.accept(pcb,epoch,self.service_.clock(),[&](Tls& tls,Bio& bio){ return self.service_.startPaired(tls,bio,epoch.trust); })){ tcp_abort(pcb); return ERR_ABRT; }
		self.epoch_=epoch; return ERR_OK;
	}
public:
	ManagerLwipPaired(ManagerAccess& access,Service& service,Tls& tls,struct netif& netif):access_(access),service_(service),tls_(tls),netif_(netif),connection_(tls,netif,closed,this),exchange_(access){}
	ManagerLwipPaired(const ManagerLwipPaired&)=delete;
	ManagerLwipPaired& operator=(const ManagerLwipPaired&)=delete;
	~ManagerLwipPaired(){ stop(); }
	void stop(){ abort(); closeListener(); usb_=time_=0; observed_={}; online_=false; }
	// 信頼・USB・アドレスが変わった場合は明示的なモード再選択を要求する。
	bool sync(std::uint32_t usb,bool available){
		const auto trust=service_.trustGeneration();
		const auto time=service_.timeGeneration();
		const bool link=usb && available && netif_is_up(&netif_) && netif_is_link_up(&netif_) && IP_IS_V4(&netif_.ip_addr) && !ip_addr_isany(&netif_.ip_addr);
		const bool changed=online_ && (!link || usb!=usb_ || time!=time_ || trust!=observed_.trust || !ip_addr_cmp(&address_,&netif_.ip_addr));
		if(changed && access_.mode()==ManagerMode::Paired){ access_.stop(); }
		if(changed || access_.mode()!=ManagerMode::Paired || (online_ && observed_.mode!=access_.generation())){ stop(); }
		if(!link || !trust || !time || !access_.generation()){ if(access_.mode()==ManagerMode::Paired){ access_.stop(); } stop(); return false; }
		if(access_.mode()!=ManagerMode::Paired){ return false; }
		usb_=usb; time_=time; address_=netif_.ip_addr; online_=true; observed_=current();
		return listener_ || listen();
	}
	void poll(std::uint32_t usb,bool available){
		if(!sync(usb,available)){ return; }
		auto clock=[&](){ return service_.clock(); }; auto isLive=[&](const ManagerClientPeer& p){ return live(p); }; auto load=[&](Image& image){ return service_.load(image); };
		auto lease=[&](const ManagerClientPeer& p,ManagerClientResource kind,std::uint64_t record){ return service_.lease(p,kind,record); };
		if(closed_){ finish(graceful_ && prepared_); return; }
		if(!connection_.active()){ return; }
		if(!validEpoch()){ abort(); return; }
		if(!peer_.channel){
			const auto result=connection_.poll(epoch_,clock()); if(result!=R::Ready){ if(closed_){ finish(false); } return; }
			ManagerClientFingerprint fingerprint{};
			if(serial_==UINT64_MAX || !validEpoch() || !connection_.authorized(epoch_,clock()) || !tls_.clientFingerprint(fingerprint)){ abort(); return; }
			peer_={fingerprint,++serial_,epoch_.mode,ManagerTransport::PairedEncrypted}; ManagerHttpPolicy policy{};
			if(!service_.open(peer_,policy) || !exchange_.begin(peer_,clock(),policy,isLive,load)){ abort(); } return;
		}
		if(!ready_){
			if(!exchange_.receivingValid(clock(),isLive,load)){ abort(); return; }
			std::uint8_t bytes[ReadChunk]{}; std::size_t count=0; const auto result=connection_.read(epoch_,clock(),bytes,sizeof(bytes),count);
			bool ok=result==R::Pending && !count;
			if(result==R::Ready && count && count<=sizeof(bytes)){ const auto parsed=exchange_.append(clock(),reinterpret_cast<const char*>(bytes),count,isLive); ready_=parsed==ManagerHttpResult::Ok; ok=ready_ || parsed==ManagerHttpResult::Incomplete; }
			volatile std::uint8_t* wipe=bytes; for(std::size_t i=0;i<sizeof(bytes);++i){ wipe[i]=0; }
			if(!ok){ abort(); } return;
		}
		if(!prepared_){
			prepared_=exchange_.execute(clock,isLive,load,lease,[&](ManagerOperation op,std::uint64_t record,std::uint8_t* out,std::size_t cap,std::size_t& count,auto guard){ return service_.read(peer_,op,record,out,cap,count,guard); });
			if(!prepared_){ abort(); return; }
		}
		if(!exchange_.permitDelivery(clock,isLive,load,lease)){ abort(); return; }
		if(!exchange_.awaitingDelivery()){
			using S=ManagerClientSend;
			const auto sent=exchange_.step(clock,isLive,load,lease,[&](const std::uint8_t* p,std::size_t n,std::size_t& count){ const auto result=connection_.write(epoch_,clock(),p,n,count); if(result==R::Ready){ return S::Written; } if(result==R::Pending){ return S::Pending; } return S::Failed; });
			if(sent==S::Failed){ abort(); return; }
		}
		// ACK確認前も認可を維持する。送信済みの暗号文は撤回できない。
		if(exchange_.awaitingDelivery()){
			if(!exchange_.permitDelivery(clock,isLive,load,lease)){ abort(); return; }
			connection_.shutdown(epoch_,clock()); if(closed_){ finish(graceful_); }
		}
	}
};
}
