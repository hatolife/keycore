#pragma once
#include <cstdint>
#include <cstring>
#define NO_SYS 1
#define LWIP_IPV4 1
#define LWIP_IPV6 0
#define IP_FORWARD 0
using u16_t=std::uint16_t;
using err_t=int;
constexpr err_t ERR_OK=0,ERR_MEM=-1,ERR_IF=-2;
constexpr unsigned NETIF_FLAG_BROADCAST=1,NETIF_FLAG_ETHARP=2,NETIF_FLAG_ETHERNET=4,IPADDR_TYPE_V4=0,SOF_BROADCAST=1,PBUF_RAW=1,PBUF_TRANSPORT=2,PBUF_POOL=3,PBUF_RAM=4;
struct ip_addr_t { std::uint8_t bytes[4]{}; };
using ip4_addr_t=ip_addr_t;
#define IP4_ADDR(p,a,b,c,d) (*(p)=ip4_addr_t{{a,b,c,d}})
#define IP_ADDR4 IP4_ADDR
extern const ip_addr_t* IP_ADDR_ANY;
struct pbuf { u16_t tot_len; std::uint8_t* data; };
struct netif { void* state=nullptr; char name[2]{}; u16_t mtu=0; std::uint8_t hwaddr_len=0,hwaddr[6]{},flags=0; ip_addr_t ip_addr{}; bool up=false,link=false; err_t (*input)(pbuf*,netif*)=nullptr; err_t (*output)(netif*,pbuf*,const ip4_addr_t*)=nullptr; err_t (*linkoutput)(netif*,pbuf*)=nullptr; };
netif* netif_add(netif*,const ip4_addr_t*,const ip4_addr_t*,const ip4_addr_t*,void*,err_t(*)(netif*),err_t(*)(pbuf*,netif*));
void netif_remove(netif*);
void netif_set_link_down(netif*);
void netif_set_link_up(netif*);
void netif_set_down(netif*);
void netif_set_up(netif*);
netif* ip_current_input_netif();
pbuf* pbuf_alloc(unsigned,u16_t,unsigned);
err_t pbuf_take(pbuf*,const void*,u16_t);
u16_t pbuf_copy_partial(pbuf*,void*,u16_t,u16_t);
unsigned pbuf_free(pbuf*);
err_t etharp_output(netif*,pbuf*,const ip4_addr_t*);
err_t ethernet_input(pbuf*,netif*);
