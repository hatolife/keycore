#include "manager_ncm_netif.hpp"
#include <cstdlib>
#include <iostream>
#include <array>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace { netif* ingress=nullptr; udp_pcb* dhcp=nullptr; unsigned frames=0,replies=0,allocated=0; bool failBind=false,failAlloc=false; }
const ip_addr_t* IP_ADDR_ANY=nullptr;
netif* netif_add(netif* n,const ip4_addr_t* ip,const ip4_addr_t* mask,const ip4_addr_t* gw,void* state,err_t(*init)(netif*),err_t(*input)(pbuf*,netif*)){ CHECK(ip->bytes[3]==1 && mask->bytes[3]==252 && gw->bytes[0]==0 && gw->bytes[3]==0); n->state=state; n->input=input; n->ip_addr=*ip; CHECK(init(n)==ERR_OK); return n; }
void netif_remove(netif* n){ CHECK(!n->up && !n->link); }
void netif_set_link_down(netif* n){ n->link=false; }
void netif_set_link_up(netif* n){ n->link=true; }
void netif_set_down(netif* n){ n->up=false; }
void netif_set_up(netif* n){ n->up=true; }
netif* ip_current_input_netif(){ return ingress; }
pbuf* pbuf_alloc(unsigned,u16_t size,unsigned){ if(failAlloc){ return nullptr; } ++allocated; return new pbuf{size,new std::uint8_t[size]}; }
err_t pbuf_take(pbuf* p,const void* src,u16_t size){ CHECK(size<=p->tot_len); std::memcpy(p->data,src,size); return ERR_OK; }
u16_t pbuf_copy_partial(pbuf* p,void* out,u16_t size,u16_t offset){ CHECK(offset+size<=p->tot_len); std::memcpy(out,p->data+offset,size); return size; }
unsigned pbuf_free(pbuf* p){ CHECK(allocated); --allocated; delete[] p->data; delete p; return 1; }
err_t etharp_output(netif*,pbuf*,const ip4_addr_t*){ return ERR_OK; }
err_t ethernet_input(pbuf* p,netif* n){ CHECK(n->up && n->link && p->tot_len==64 && p->data[0]==42); ++frames; pbuf_free(p); return ERR_OK; }
udp_pcb* udp_new_ip_type(unsigned type){ CHECK(type==IPADDR_TYPE_V4 && !dhcp); dhcp=new udp_pcb; return dhcp; }
void udp_bind_netif(udp_pcb* p,const netif* n){ p->bound=n; }
err_t udp_bind(udp_pcb* p,const ip_addr_t* ip,u16_t port){ CHECK(p->bound && p->so_options==SOF_BROADCAST && !ip && port==67); if(failBind){ return ERR_IF; } return ERR_OK; }
void udp_recv(udp_pcb* p,void(*f)(void*,udp_pcb*,pbuf*,const ip_addr_t*,u16_t),void* ctx){ p->recv=f; p->ctx=ctx; }
void udp_remove(udp_pcb* p){ CHECK(p==dhcp); delete p; dhcp=nullptr; }
err_t udp_sendto_if_src(udp_pcb* p,pbuf* data,const ip_addr_t* dst,u16_t port,netif* n,const ip_addr_t* src){ CHECK(p==dhcp && n==p->bound && dst->bytes[0]==255 && dst->bytes[3]==255 && src->bytes[3]==1 && port==68 && data->tot_len==300 && data->data[242]==2); ++replies; return ERR_OK; }
struct Link {
	ManagerNcmLinkState state{}; bool writable=true; unsigned renews=0,transmits=0;
	ManagerNcmLinkState sample() const{ return state; }
	bool canTransmit(u16_t n){ CHECK(n==64); return writable; }
	bool transmit(void* p,u16_t n){ CHECK(p && n==64); ++transmits; return true; }
	void renew(){ ++renews; }
};
struct Http { unsigned stops=0,offline=0,polls=0; bool online=false; void sync(std::uint32_t,bool ready){ if(!ready){ ++offline; } online=ready; } void poll(std::uint32_t,bool ready){ CHECK(ready==online); ++polls; } void stop(){ ++stops; online=false; } };
void testNetif(){
	netif n,other; Link link; Http http; ManagerNcmNetif<Link,Http> port(n,link,http);
	const std::uint8_t mac[]={2,1,2,3,4,5},bad[]={1,1,2,3,4,5};
	CHECK(!port.start(bad)); failBind=true; CHECK(!port.start(mac) && !dhcp && http.stops==1); failBind=false;
	CHECK(port.start(mac) && !port.start(mac) && n.hwaddr[5]==4 && n.mtu==1500 && !n.up && !n.link);
	std::uint8_t frame[64]{}; frame[0]=42; CHECK(port.receive(frame,64)); port.poll(); CHECK(frames==0);
	link.state={1,true}; port.poll(); CHECK(n.up && n.link && http.online);
	CHECK(port.receive(frame,64) && !port.receive(frame,64)); port.poll(); CHECK(frames==1 && !allocated);
	CHECK(port.receive(frame,64)); link.state={2,true}; port.poll(); CHECK(frames==1 && http.online && http.offline);
	CHECK(port.receive(frame,64)); failAlloc=true; port.poll(); failAlloc=false; CHECK(frames==1 && !allocated);
	auto* p=pbuf_alloc(PBUF_RAW,64,PBUF_RAM); pbuf_take(p,frame,64); link.writable=false; CHECK(n.linkoutput(&n,p)==ERR_MEM); link.writable=true; CHECK(n.linkoutput(&n,p)==ERR_OK && link.transmits==1);
	std::uint8_t dest[64]; CHECK(port.copyTransmit(dest,p,64)==64 && dest[0]==42); CHECK(!port.copyTransmit(dest,p,63)); pbuf_free(p);
	std::array<std::uint8_t,300> req{}; req[0]=1; req[1]=1; req[2]=6; req[28]=2; req[236]=99; req[237]=130; req[238]=83; req[239]=99; req[240]=53; req[241]=1; req[242]=1; req[243]=255;
	auto request=[&](netif* input,u16_t srcPort){ ingress=input; auto* p=pbuf_alloc(PBUF_RAW,req.size(),PBUF_POOL); pbuf_take(p,req.data(),req.size()); dhcp->recv(dhcp->ctx,dhcp,p,nullptr,srcPort); ingress=nullptr; CHECK(!allocated); };
	request(&other,68); request(&n,67); CHECK(!replies); request(&n,68); CHECK(replies==1);
	link.state={2,false}; request(&n,68); CHECK(replies==1); port.poll(); CHECK(!n.up && !n.link && !http.online);
	link.state={2,true}; port.poll(); CHECK(http.online); CHECK(port.receive(frame,64)); port.stop(); CHECK(!dhcp && !http.online && !allocated); port.poll(); CHECK(frames==1);
}
int main(){ testNetif(); std::cout<<"manager NCM netif tests PASS\n"; }
