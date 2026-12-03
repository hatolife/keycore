#pragma once
#include "manager_ncm_frame.hpp"
#include "manager_usb_dhcp.hpp"
#include <lwip/netif.h>
#include <lwip/udp.h>
#include <lwip/etharp.h>
#include <netif/ethernet.h>
#if !NO_SYS || !LWIP_IPV4 || LWIP_IPV6 || IP_FORWARD
#error Manager NCM requires isolated IPv4 NO_SYS lwIP without forwarding
#endif
namespace keycore {
struct ManagerNcmLinkState { std::uint32_t generation=0; bool ready=false; };
// lwip_init後の専用netif。LinkはUSB/alternate settingを含む失効世代、即時コピー送信、受信再開を提供する。
// HttpはManagerLwipBasic等。netif/Link/Httpは本オブジェクトより長寿命、全操作はcore0の単一実行文脈とする。
template<class Link,class Http> class ManagerNcmNetif {
	struct netif& netif_;
	Link& link_;
	Http& http_;
	ManagerNcmFrame<> frame_;
	struct udp_pcb* dhcp_=nullptr;
	std::uint8_t mac_[6]{};
	bool added_=false;
	bool live() const{ const auto s=link_.sample(); return added_ && s.ready && frame_.online(s.generation); }
	static err_t initNetif(struct netif* n){
		auto& self=*static_cast<ManagerNcmNetif*>(n->state);
		n->name[0]='k'; n->name[1]='c'; n->mtu=1500; n->hwaddr_len=6; std::memcpy(n->hwaddr,self.mac_,6);
		n->flags=NETIF_FLAG_BROADCAST|NETIF_FLAG_ETHARP|NETIF_FLAG_ETHERNET; n->output=etharp_output; n->linkoutput=output; return ERR_OK;
	}
	static err_t output(struct netif* n,struct pbuf* p){
		auto& self=*static_cast<ManagerNcmNetif*>(n->state);
		if(!self.live() || !p || p->tot_len<14 || p->tot_len>1514){ return ERR_IF; }
		if(!self.link_.canTransmit(p->tot_len)){ return ERR_MEM; }
		self.link_.transmit(p,p->tot_len); return ERR_OK;
	}
	static void receiveDhcp(void* ctx,struct udp_pcb* pcb,struct pbuf* p,const ip_addr_t*,u16_t port){
		auto& self=*static_cast<ManagerNcmNetif*>(ctx);
		if(!p){ return; }
		const auto size=p->tot_len; std::uint8_t request[ManagerUsbDhcp::MaxRequest]; std::uint8_t reply[ManagerUsbDhcp::ReplySize];
		const bool copied=self.live() && port==68 && ip_current_input_netif()==&self.netif_ && size<=sizeof(request) && pbuf_copy_partial(p,request,size,0)==size;
		pbuf_free(p);
		const std::uint8_t server[]={192,168,7,1},client[]={192,168,7,2},mask[]={255,255,255,252};
		if(!copied || !ManagerUsbDhcp::reply(request,size,server,client,mask,reply,sizeof(reply))){ return; }
		auto* out=pbuf_alloc(PBUF_TRANSPORT,sizeof(reply),PBUF_RAM); if(!out){ return; }
		ip_addr_t dst; IP_ADDR4(&dst,255,255,255,255);
		if(pbuf_take(out,reply,sizeof(reply))==ERR_OK){ udp_sendto_if_src(pcb,out,&dst,68,&self.netif_,&self.netif_.ip_addr); }
		pbuf_free(out);
	}
	void sync(ManagerNcmLinkState s){
		if(frame_.sync(s.generation,s.ready)){
			http_.sync(s.generation,false); netif_set_link_down(&netif_); netif_set_down(&netif_);
			if(frame_.online(s.generation)){ netif_set_up(&netif_); netif_set_link_up(&netif_); }
		}
		http_.sync(s.generation,frame_.online(s.generation));
	}
public:
	ManagerNcmNetif(struct netif& n,Link& link,Http& http):netif_(n),link_(link),http_(http){}
	ManagerNcmNetif(const ManagerNcmNetif&)=delete;
	ManagerNcmNetif& operator=(const ManagerNcmNetif&)=delete;
	~ManagerNcmNetif(){ stop(); }
	// 固定IPv4は単一接続試験用。デフォルトnetif・経路・DNSを設定しない。
	bool start(const std::uint8_t* hostMac){
		if(added_ || !hostMac || (hostMac[0]&3)!=2){ return false; }
		std::memcpy(mac_,hostMac,6); mac_[5]^=1;
		ip4_addr_t ip,mask,gw; IP4_ADDR(&ip,192,168,7,1); IP4_ADDR(&mask,255,255,255,252); IP4_ADDR(&gw,0,0,0,0);
		if(!netif_add(&netif_,&ip,&mask,&gw,this,initNetif,ethernet_input)){ return false; }
		added_=true; dhcp_=udp_new_ip_type(IPADDR_TYPE_V4);
		if(!dhcp_){ stop(); return false; }
		udp_bind_netif(dhcp_,&netif_); ip_set_option(dhcp_,SOF_BROADCAST);
		if(udp_bind(dhcp_,IP_ADDR_ANY,67)!=ERR_OK){ stop(); return false; }
		udp_recv(dhcp_,receiveDhcp,this); return true;
	}
	void stop(){
		if(!added_){ return; }
		frame_.sync(0,false); http_.stop(); if(dhcp_){ udp_remove(dhcp_); dhcp_=nullptr; }
		netif_set_link_down(&netif_); netif_set_down(&netif_); netif_remove(&netif_); added_=false;
	}
	// TinyUSBコールバックではコピーだけを行う。lwIPとHTTPを再入させない。
	bool receive(const std::uint8_t* src,std::uint16_t size){ const auto s=link_.sample(); return frame_.receive(s.generation,added_ && s.ready,src,size); }
	static std::uint16_t copyTransmit(std::uint8_t* dst,void* ref,std::uint16_t size){
		auto* p=static_cast<struct pbuf*>(ref); if(!dst || !p || size!=p->tot_len || size>1514){ return 0; } return pbuf_copy_partial(p,dst,size,0);
	}
	// タイマー処理は外側が担当する。1回のpollで最大1フレームを処理する。
	void poll(){
		if(!added_){ return; }
		auto s=link_.sample(); sync(s);
		if(frame_.online(s.generation)){
			frame_.drain(s.generation,s.ready,[&](const std::uint8_t* data,std::size_t size){
				auto* p=pbuf_alloc(PBUF_RAW,static_cast<u16_t>(size),PBUF_POOL); if(!p){ return; }
				if(pbuf_take(p,data,size)!=ERR_OK || netif_.input(p,&netif_)!=ERR_OK){ pbuf_free(p); }
			});
			if(live()){ link_.renew(); }
		}
		s=link_.sample(); sync(s); http_.poll(s.generation,frame_.online(s.generation));
	}
};
}
