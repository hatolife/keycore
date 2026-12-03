#pragma once
#include <cstdint>
#include <cstddef>
using err_t=int;
using u16_t=std::uint16_t;
constexpr err_t ERR_OK=0,ERR_MEM=-1,ERR_ABRT=-13,ERR_VAL=-6;
constexpr unsigned IPADDR_TYPE_V4=0,TCP_WRITE_FLAG_COPY=1;
struct ip_addr_t { std::uint32_t addr=0; bool v4=true; };
struct netif { ip_addr_t ip_addr{}; bool up=true,link=true; };
inline bool netif_is_up(const netif* n){ return n->up; }
inline bool netif_is_link_up(const netif* n){ return n->link; }
inline bool IP_IS_V4(const ip_addr_t* ip){ return ip->v4; }
inline bool ip_addr_isany(const ip_addr_t* ip){ return !ip->addr; }
inline bool ip_addr_cmp(const ip_addr_t* a,const ip_addr_t* b){ return a->addr==b->addr && a->v4==b->v4; }
struct pbuf { pbuf* next; void* payload; u16_t tot_len,len; };
struct tcp_pcb;
using tcp_accept_fn=err_t(*)(void*,tcp_pcb*,err_t);
using tcp_recv_fn=err_t(*)(void*,tcp_pcb*,pbuf*,err_t);
using tcp_sent_fn=err_t(*)(void*,tcp_pcb*,u16_t);
using tcp_err_fn=void(*)(void*,err_t);
struct tcp_pcb { void* arg=nullptr; tcp_accept_fn accept=nullptr; tcp_recv_fn recv=nullptr; tcp_sent_fn sent=nullptr; tcp_err_fn error=nullptr; const netif* bound=nullptr; ip_addr_t address{}; u16_t port=0,sndbuf=64; };
netif* ip_current_input_netif();
unsigned pbuf_free(pbuf* p);
tcp_pcb* tcp_new_ip_type(unsigned type);
void tcp_bind_netif(tcp_pcb* pcb,const netif* n);
err_t tcp_bind(tcp_pcb* pcb,const ip_addr_t* ip,u16_t port);
tcp_pcb* tcp_listen_with_backlog_and_err(tcp_pcb* pcb,unsigned backlog,err_t* err);
void tcp_arg(tcp_pcb* pcb,void* arg);
void tcp_accept(tcp_pcb* pcb,tcp_accept_fn fn);
void tcp_recv(tcp_pcb* pcb,tcp_recv_fn fn);
void tcp_sent(tcp_pcb* pcb,tcp_sent_fn fn);
void tcp_err(tcp_pcb* pcb,tcp_err_fn fn);
void tcp_recved(tcp_pcb* pcb,u16_t len);
u16_t tcp_sndbuf(tcp_pcb* pcb);
err_t tcp_write(tcp_pcb* pcb,const void* data,u16_t len,unsigned flags);
err_t tcp_output(tcp_pcb* pcb);
err_t tcp_close(tcp_pcb* pcb);
void tcp_abort(tcp_pcb* pcb);
