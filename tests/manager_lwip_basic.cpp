#include "manager_lwip_basic.hpp"
#include <keycore/manager_http_ui.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace { netif* ingress=nullptr; tcp_pcb* listener=nullptr; unsigned freed=0,aborts=0,closes=0,received=0; bool failWrite=false,stallWrite=false; std::string output; }
netif* ip_current_input_netif(){ return ingress; }
unsigned pbuf_free(pbuf* p){ unsigned count=0; while(p){ ++count; p=p->next; } freed+=count; return count; }
tcp_pcb* tcp_new_ip_type(unsigned type){ CHECK(type==IPADDR_TYPE_V4); return new tcp_pcb; }
void tcp_bind_netif(tcp_pcb* pcb,const netif* n){ pcb->bound=n; }
err_t tcp_bind(tcp_pcb* pcb,const ip_addr_t* ip,u16_t port){ CHECK(pcb->bound && ip->addr && port==80); pcb->address=*ip; pcb->port=port; return ERR_OK; }
tcp_pcb* tcp_listen_with_backlog_and_err(tcp_pcb* pcb,unsigned backlog,err_t* err){ CHECK(!listener && backlog==1); *err=ERR_OK; listener=pcb; return pcb; }
void tcp_arg(tcp_pcb* pcb,void* arg){ pcb->arg=arg; }
void tcp_accept(tcp_pcb* pcb,tcp_accept_fn fn){ pcb->accept=fn; }
void tcp_recv(tcp_pcb* pcb,tcp_recv_fn fn){ pcb->recv=fn; }
void tcp_sent(tcp_pcb* pcb,tcp_sent_fn fn){ pcb->sent=fn; }
void tcp_err(tcp_pcb* pcb,tcp_err_fn fn){ pcb->error=fn; }
void tcp_recved(tcp_pcb*,u16_t len){ received+=len; }
u16_t tcp_sndbuf(tcp_pcb* pcb){ return pcb->sndbuf; }
err_t tcp_write(tcp_pcb* pcb,const void* data,u16_t len,unsigned flags){ CHECK(flags==TCP_WRITE_FLAG_COPY && len<=pcb->sndbuf); if(failWrite){ return ERR_VAL; } if(stallWrite){ return ERR_MEM; } pcb->sndbuf-=len; output.append(static_cast<const char*>(data),len); return ERR_OK; }
err_t tcp_output(tcp_pcb*){ return ERR_OK; }
err_t tcp_close(tcp_pcb* pcb){ if(listener==pcb){ listener=nullptr; }else{ CHECK(!pcb->arg && !pcb->recv && !pcb->sent && !pcb->error); ++closes; } delete pcb; return ERR_OK; }
void tcp_abort(tcp_pcb* pcb){ ++aborts; auto err=pcb->error; auto arg=pcb->arg; delete pcb; if(err){ err(arg,ERR_ABRT); } }
struct Fixture {
	ManagerAccess access{{true,true,false}};
	netif management{{1,true}},other{{2,true}};
	unsigned closed=0,calls=0; std::uint32_t now=1; bool allowed=true,stream=false; std::string token;
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* ctx,std::uint64_t){ ++static_cast<Fixture*>(ctx)->closed; },this};
	ManagerHttpExchange<> exchange{channel};
	ManagerUsbHttp<> port{access,exchange,&management};
	ManagerLwipBasic<ManagerUsbHttp<>,Fixture> basic{port,*this,management};
	std::uint32_t clock() const{ return now; }
	bool random(std::uint8_t* p,std::size_t n){ std::memset(p,1,n); return true; }
	bool render(const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail){ token=csrf;
		if(stream){
			static const char body[32768]={'<','h','t','m','l','>'};
			CHECK(tail && ManagerHttpResponse::header(ManagerHttpStatus::Ok,sizeof(body),"21bCfIUz2MPe48ma8QYNSv6bEx7k55JnetxsLbk9AKU=",out,cap,n)); *tail={body,sizeof(body)}; return true;
		}
		return ManagerHttpUi::render(r,access,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,cap,n)==ManagerUiResult::Ok; }
	ManagerHttpStatus api(const ManagerHttpRequest&,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t*,std::size_t,std::size_t& n){ CHECK(p.transport==ManagerTransport::Http); ++calls; n=0; return ManagerHttpStatus::Ok; }
	bool permit(const ManagerHttpPeer&){ return allowed; }
	tcp_pcb* accept(netif* n,bool accepted=true){ CHECK(listener); ingress=n; auto* pcb=new tcp_pcb; CHECK(listener->accept(listener->arg,pcb,ERR_OK)==(accepted?ERR_OK:ERR_ABRT)); ingress=nullptr; if(!accepted){ return nullptr; } return pcb; }
	err_t recv(tcp_pcb* pcb,std::string s,netif* n,bool split=false){ ingress=n; pbuf tail{nullptr,&s[s.size()/2],static_cast<u16_t>(s.size()-s.size()/2),static_cast<u16_t>(s.size()-s.size()/2)}; pbuf head{split?&tail:nullptr,&s[0],static_cast<u16_t>(s.size()),static_cast<u16_t>(split?s.size()/2:s.size())}; auto result=pcb->recv(pcb->arg,pcb,&head,ERR_OK); ingress=nullptr; return result; }
	void poll(){ basic.poll(1,true); }
	void ack(tcp_pcb* pcb){ const auto n=static_cast<u16_t>(64-pcb->sndbuf); pcb->sndbuf=64; CHECK(pcb->sent(pcb->arg,pcb,n)==ERR_OK); }
	void drain(tcp_pcb* pcb,bool peerFin=false){
		const auto before=closes;
		for(unsigned i=0;i<1000 && closes==before;++i){
			poll(); if(closes!=before){ break; } ack(pcb);
			if(peerFin){
				const auto end=output.find("\r\n\r\n"),length=output.find("Content-Length: ");
				if(end!=std::string::npos && length!=std::string::npos && output.size()==end+4+std::stoul(output.substr(length+16))){
					ingress=&management; CHECK(pcb->recv(pcb->arg,pcb,nullptr,ERR_OK)==ERR_OK); ingress=nullptr; peerFin=false;
				}
			}
		}
		CHECK(closes==before+1 && !peerFin);
	}
	std::string post(){ return "POST /api/v1/test HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+token+"\r\n\r\n"; }
};
int main(){
	Fixture f; f.poll(); CHECK(!listener);
	CHECK(f.access.select(ManagerMode::Basic,true)); f.poll(); CHECK(listener && listener->bound==&f.management && listener->address.addr==1); f.accept(&f.other,false);
	const std::string get="GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n";
	auto* pcb=f.accept(&f.management); f.accept(&f.management,false); CHECK(f.recv(pcb,get,&f.management,true)==ERR_OK && received==get.size() && freed==2 && f.token.empty());
	stallWrite=true; f.poll(); CHECK(output.empty()); stallWrite=false; f.drain(pcb,true); CHECK(output.find(f.token)!=std::string::npos && f.closed==0 && f.basic.diagnosticFin()==1 && f.basic.diagnosticDelivered()==1);
	output.clear(); pcb=f.accept(&f.management); CHECK(f.recv(pcb,f.post(),&f.management)==ERR_OK && f.calls==0); f.drain(pcb); CHECK(f.calls==1 && output.find("HTTP/1.1 200")==0 && f.basic.diagnosticDelivered()==2);
	pcb=f.accept(&f.management); CHECK(f.recv(pcb,f.post()+"x",&f.management,true)==ERR_ABRT && f.calls==1);
	pcb=f.accept(&f.management); CHECK(f.recv(pcb,f.post(),&f.other)==ERR_ABRT);
	pcb=f.accept(&f.management); CHECK(f.recv(pcb,f.post(),&f.management)==ERR_OK); f.allowed=false; const auto before=aborts; f.poll(); CHECK(aborts==before+1); f.allowed=true;
	pcb=f.accept(&f.management); CHECK(f.recv(pcb,f.post(),&f.management)==ERR_OK); failWrite=true; f.poll(); failWrite=false; CHECK(aborts==before+2);
	pcb=f.accept(&f.management); const auto err=pcb->error; void* ctx=pcb->arg; delete pcb; err(ctx,ERR_ABRT);
	pcb=f.accept(&f.management); CHECK(f.recv(pcb,"GET ",&f.management)==ERR_OK); f.now+=5000; f.poll(); CHECK(aborts==before+3);
	pcb=f.accept(&f.management); CHECK(f.recv(pcb,f.post(),&f.management)==ERR_OK); f.poll(); f.management.ip_addr.addr=3; f.poll(); CHECK(!listener && f.closed==1 && f.access.mode()==ManagerMode::Restricted);
	CHECK(f.access.select(ManagerMode::Basic,true)); f.poll(); CHECK(listener && listener->address.addr==3);
	// 16KiBを超える静的本文を5KiB応答枠から分割送信し、ACKまで待つ。
	f.stream=true; output.clear(); pcb=f.accept(&f.management); CHECK(f.recv(pcb,get,&f.management)==ERR_OK);
	f.drain(pcb,true); const auto body=output.find("\r\n\r\n")+4;
	CHECK(output.find("Content-Length: 32768\r\n")!=std::string::npos && output.size()==body+32768 && output.substr(body,6)=="<html>");
	CHECK(output.find_first_not_of('\0',body+6)==std::string::npos);
	// 静的本文送信中でもモード失効時には中断する。
	f.access.stop(); f.poll(); CHECK(f.access.select(ManagerMode::Basic,true)); f.poll();
	output.clear(); pcb=f.accept(&f.management); CHECK(f.recv(pcb,get,&f.management)==ERR_OK);
	while(output.size()<1024){ f.poll(); f.ack(pcb); }
	const auto sent=output.size(); f.allowed=false; f.poll(); CHECK(output.size()==sent); f.allowed=true;
	CHECK(f.access.select(ManagerMode::Secure,true)); f.accept(&f.management,false); f.poll(); CHECK(!listener);
	f.management.link=false; f.poll(); CHECK(!listener && f.access.mode()==ManagerMode::Restricted);
	std::cout<<"manager lwIP Basic port tests PASS\n";
}
