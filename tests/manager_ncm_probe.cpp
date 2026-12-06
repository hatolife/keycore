#include "manager_ncm_probe.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
netif* ingress=nullptr;
tcp_pcb* listener=nullptr;
unsigned aborts=0,closes=0,received=0;
std::string output;
}
netif* ip_current_input_netif(){ return ingress; }
unsigned pbuf_free(pbuf* p){ unsigned count=0; while(p){ ++count; p=p->next; } return count; }
tcp_pcb* tcp_new_ip_type(unsigned type){ CHECK(type==IPADDR_TYPE_V4); return new tcp_pcb; }
void tcp_bind_netif(tcp_pcb* pcb,const netif* n){ pcb->bound=n; }
err_t tcp_bind(tcp_pcb* pcb,const ip_addr_t* ip,u16_t port){ CHECK(pcb->bound && ip->addr && port==8080); pcb->address=*ip; pcb->port=port; return ERR_OK; }
tcp_pcb* tcp_listen_with_backlog_and_err(tcp_pcb* pcb,unsigned backlog,err_t* err){ CHECK(!listener && backlog==1); *err=ERR_OK; listener=pcb; return pcb; }
void tcp_arg(tcp_pcb* pcb,void* arg){ pcb->arg=arg; }
void tcp_accept(tcp_pcb* pcb,tcp_accept_fn fn){ pcb->accept=fn; }
void tcp_recv(tcp_pcb* pcb,tcp_recv_fn fn){ pcb->recv=fn; }
void tcp_err(tcp_pcb* pcb,tcp_err_fn fn){ pcb->error=fn; }
void tcp_recved(tcp_pcb*,u16_t len){ received+=len; }
err_t tcp_write(tcp_pcb*,const void* data,u16_t len,unsigned flags){ CHECK(flags==TCP_WRITE_FLAG_COPY); output.append(static_cast<const char*>(data),len); return ERR_OK; }
err_t tcp_close(tcp_pcb* pcb){ if(listener==pcb){ listener=nullptr; }else{ CHECK(!pcb->arg && !pcb->recv && !pcb->error); ++closes; } delete pcb; return ERR_OK; }
void tcp_abort(tcp_pcb* pcb){ ++aborts; auto err=pcb->error; auto arg=pcb->arg; delete pcb; if(err){ err(arg,ERR_ABRT); } }
namespace {
tcp_pcb* connect(netif& n,bool expected=true){
	CHECK(listener); ingress=&n; auto* pcb=new tcp_pcb;
	CHECK(listener->accept(listener->arg,pcb,ERR_OK)==(expected?ERR_OK:ERR_ABRT));
	ingress=nullptr; if(!expected){ return nullptr; } return pcb;
}
err_t recv(tcp_pcb* pcb,netif& n,std::string bytes){
	ingress=&n; const auto size=static_cast<u16_t>(bytes.size());
	pbuf p{nullptr,&bytes[0],size,size}; const auto result=pcb->recv(pcb->arg,pcb,&p,ERR_OK); ingress=nullptr; return result;
}
}
int main(){
	netif management{{1,true}},other{{2,true}};
	unsigned status=3; ManagerNcmProbe probe{management,[](void* ctx){ return *static_cast<unsigned*>(ctx); },&status,[](void*){ return ManagerNcmProbeDetails{10,2,1,1,1,0,0,1,2,4100,7,6,0,0,0}; }};
	probe.poll(1,false,0); CHECK(!listener);
	probe.poll(1,true,1); CHECK(listener && listener->bound==&management && listener->port==8080);
	connect(other,false); auto* pcb=connect(management); connect(management,false);
	CHECK(recv(pcb,management,"GET / HTTP/1.1\r\nHost: 192.168.7.1:8080\r\n")==ERR_OK && output.empty());
	CHECK(recv(pcb,management,"\r\n")==ERR_OK && closes==1 && output.find("HTTP/1.1 200 OK")==0 && output.find("status=3\nhttp_event=10\naccepted=2\ndelivered=1\npeer_fin=1\ngpio=1\nraw=0\nstable=0\neligible=1\nedges=2\nmax_low_ms=4100\nmax_gap_ms=7\nmax_held_gap_ms=6\nblocked_samples=0\nfired=0\nselected=0\n")!=std::string::npos);
	output.clear(); status=2; pcb=connect(management);
	CHECK(recv(pcb,management,"GET / HTTP/1.0\r\n\r\n")==ERR_OK && output.find("status=2\n")!=std::string::npos);
	output.clear(); pcb=connect(management); CHECK(recv(pcb,management,"POST / HTTP/1.1\r\n\r\n")==ERR_ABRT && output.empty());
	pcb=connect(management); CHECK(recv(pcb,management,std::string(1024,'x'))==ERR_ABRT);
	pcb=connect(management); CHECK(recv(pcb,other,"GET / HTTP/1.0\r\n\r\n")==ERR_ABRT);
	const auto before=aborts; connect(management); probe.poll(1,true,5001); CHECK(aborts==before+1);
	connect(management); probe.poll(2,true,5002); CHECK(aborts==before+2 && listener);
	connect(management); probe.poll(2,false,5003); CHECK(aborts==before+3 && !listener);
	std::cout<<"PASS\n";
}
