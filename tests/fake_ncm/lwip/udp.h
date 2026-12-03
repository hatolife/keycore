#pragma once
#include "netif.h"
struct udp_pcb { unsigned so_options=0; const netif* bound=nullptr; void* ctx=nullptr; void (*recv)(void*,udp_pcb*,pbuf*,const ip_addr_t*,u16_t)=nullptr; };
inline void ip_set_option(udp_pcb* p,unsigned v){ p->so_options|=v; }
udp_pcb* udp_new_ip_type(unsigned);
void udp_bind_netif(udp_pcb*,const netif*);
err_t udp_bind(udp_pcb*,const ip_addr_t*,u16_t);
void udp_recv(udp_pcb*,void(*)(void*,udp_pcb*,pbuf*,const ip_addr_t*,u16_t),void*);
void udp_remove(udp_pcb*);
err_t udp_sendto_if_src(udp_pcb*,pbuf*,const ip_addr_t*,u16_t,netif*,const ip_addr_t*);
