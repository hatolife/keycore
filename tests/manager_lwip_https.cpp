#include "manager_lwip_https.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace { netif* ingress=nullptr; unsigned freed=0,aborts=0,closes=0,received=0; err_t outputResult=ERR_OK,closeResult=ERR_OK; std::string output; tcp_pcb* listener=nullptr; }
netif* ip_current_input_netif(){ return ingress; }
unsigned pbuf_free(pbuf* p){ unsigned n=0; while(p){ ++n; p=p->next; } freed+=n; return n; }
void tcp_arg(tcp_pcb* pcb,void* arg){ pcb->arg=arg; }
void tcp_recv(tcp_pcb* pcb,tcp_recv_fn fn){ pcb->recv=fn; }
void tcp_sent(tcp_pcb* pcb,tcp_sent_fn fn){ pcb->sent=fn; }
void tcp_err(tcp_pcb* pcb,tcp_err_fn fn){ pcb->error=fn; }
void tcp_recved(tcp_pcb*,u16_t n){ received+=n; }
u16_t tcp_sndbuf(tcp_pcb* pcb){ return pcb->sndbuf; }
err_t tcp_write(tcp_pcb* pcb,const void* data,u16_t n,unsigned flags){ CHECK(flags==TCP_WRITE_FLAG_COPY && n<=pcb->sndbuf); pcb->sndbuf-=n; output.append(static_cast<const char*>(data),n); return ERR_OK; }
err_t tcp_output(tcp_pcb*){ return outputResult; }
err_t tcp_close(tcp_pcb* pcb){ if(pcb==listener){ listener=nullptr; delete pcb; return ERR_OK; } CHECK(!pcb->arg && !pcb->recv && !pcb->sent && !pcb->error); if(closeResult==ERR_OK){ ++closes; delete pcb; } return closeResult; }
void tcp_abort(tcp_pcb* pcb){ ++aborts; CHECK(!pcb->arg && !pcb->recv && !pcb->sent && !pcb->error); delete pcb; }
using Bio=ManagerLwipTlsBio<-2,-3,-4,512>;
struct Tls {
	enum class Result { Pending, Ready, Closed, Failed };
	Bio* bio=nullptr; bool ready=false,allowHandshake=true;
	void close(){ ready=false; bio=nullptr; }
	bool established() const{ return ready; }
	Result handshake(){ CHECK(bio); if(!allowHandshake){ return Result::Pending; } ready=true; return Result::Ready; }
	Result read(std::uint8_t* p,std::size_t n,std::size_t& count){ const auto r=Bio::recv(bio,p,n); if(r==-2){ return Result::Pending; } if(r<0){ return Result::Failed; } count=static_cast<std::size_t>(r); return Result::Ready; }
	Result write(const std::uint8_t* p,std::size_t n,std::size_t& count){ const auto r=Bio::send(bio,p,n); if(r==-3){ return Result::Pending; } if(r<0){ return Result::Failed; } count=static_cast<std::size_t>(r); return Result::Ready; }
	Result shutdown(){ const std::uint8_t notify=0; std::size_t n=0; const auto r=write(&notify,1,n); if(r==Result::Ready){ return Result::Closed; } return r; }
};
using Result=Tls::Result;
tcp_pcb* tcp_new_ip_type(unsigned){ return new tcp_pcb; }
void tcp_bind_netif(tcp_pcb* p,const netif* n){ p->bound=n; }
err_t tcp_bind(tcp_pcb* p,const ip_addr_t* a,u16_t port){ p->address=*a; p->port=port; return ERR_OK; }
tcp_pcb* tcp_listen_with_backlog_and_err(tcp_pcb* p,unsigned backlog,err_t* err){ CHECK(!listener && backlog==1 && p->port==443 && p->bound); *err=ERR_OK; listener=p; return p; }
void tcp_accept(tcp_pcb* p,tcp_accept_fn fn){ p->accept=fn; }
struct Fixture {
	ManagerAccess access{{true,true,false}};
	netif management{},other{}; Tls tls; unsigned retired=0,apiCalls=0,success=0,failure=0;
	std::uint32_t now=1,trust=3,usb=1; std::uint64_t previous=0;
	std::string token; bool allow=true,available=true,changeTrustOnPermit=false;
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* ctx,std::uint64_t){ ++static_cast<Fixture*>(ctx)->retired; },this};
	ManagerHttpExchange<> exchange{channel}; ManagerUsbHttp<5120,5120,17> port{access,exchange,&management};
	ManagerLwipHttps<decltype(port),Fixture,Tls,Bio,32,100> https{port,*this,tls,management};
	Fixture(){ management.ip_addr.addr=1; output.clear(); CHECK(https.sync(usb,available)); }
	std::uint32_t clock() const{ return now; }
	std::uint32_t trustGeneration() const{ return trust; }
	bool startTls(Tls& t,Bio& bio,std::uint32_t generation){ CHECK(generation==trust && generation); t.bio=&bio; return true; }
	bool random(std::uint8_t* p,std::size_t n){ std::memset(p,0x3a,n); return true; }
	bool render(const ManagerHttpRequest&,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n){ CHECK(p.transport==ManagerTransport::VerifiedHttps && p.usbManagement); token=csrf; return ManagerHttpResponse::header(ManagerHttpStatus::Ok,0,nullptr,out,cap,n); }
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){ CHECK(r.post && p.transport==ManagerTransport::VerifiedHttps && cap>=3); ++apiCalls; std::memcpy(out,"abc",3); n=3; return ManagerHttpStatus::Ok; }
	bool permit(const ManagerHttpPeer& p){ CHECK(p.transport==ManagerTransport::VerifiedHttps); if(changeTrustOnPermit){ ++trust; } return allow; }
	void responseComplete(std::uint64_t id,bool ok){ CHECK(id>previous); previous=id; if(ok){ ++success; }else{ ++failure; } }
	void poll(){ https.poll(usb,available); }
	void secure(){ CHECK(access.select(ManagerMode::Secure,true)); poll(); CHECK(listener && listener->bound==&management); }
	tcp_pcb* accept(netif* n,bool ok=true){ CHECK(listener); auto* p=new tcp_pcb; ingress=n; const auto result=listener->accept(listener->arg,p,ERR_OK); ingress=nullptr; CHECK(result==(ok?ERR_OK:ERR_ABRT)); if(!ok){ return nullptr; } return p; }
	void receive(tcp_pcb* p,std::string s){ pbuf b{nullptr,&s[0],static_cast<u16_t>(s.size()),static_cast<u16_t>(s.size())}; ingress=&management; CHECK(p->recv(p->arg,p,&b,ERR_OK)==ERR_OK); ingress=nullptr; }
	void ack(tcp_pcb* p){ const auto n=static_cast<u16_t>(64-p->sndbuf); if(n){ p->sndbuf+=n; CHECK(p->sent(p->arg,p,n)==ERR_OK); } }
	void drain(tcp_pcb* p){ const auto before=success+failure; for(unsigned i=0;i<1000 && success+failure==before;++i){ ack(p); poll(); } CHECK(success+failure==before+1); }
	void get(tcp_pcb* p){ receive(p,"GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n"); }
	void post(tcp_pcb* p){ receive(p,"POST /api/v1/test HTTP/1.1\r\nHost: keycore.local\r\nOrigin: https://keycore.local\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+token+"\r\n\r\n"); }
};
void testExchange(){
	Fixture f; CHECK(!listener); CHECK(f.access.select(ManagerMode::Basic,true)); f.poll(); CHECK(!listener); f.secure(); f.accept(&f.other,false);
	auto* p=f.accept(&f.management); f.accept(&f.management,false); f.tls.allowHandshake=false; f.get(p); f.poll(); CHECK(f.token.empty() && f.apiCalls==0); f.tls.allowHandshake=true; f.poll();
	for(unsigned i=0;i<12;++i){ f.poll(); } CHECK(!f.token.empty() && f.success==0 && f.failure==0 && p->sndbuf==0);
	f.drain(p); CHECK(f.success==1 && f.failure==0 && f.retired==0);
	output.clear(); p=f.accept(&f.management); f.poll(); f.post(p); f.drain(p); CHECK(f.success==2 && f.apiCalls==1 && f.retired==0 && output.find("abc")!=std::string::npos);
	p=f.accept(&f.management); f.poll(); f.post(p); for(unsigned i=0;i<12;++i){ f.poll(); } CHECK(f.apiCalls==2 && f.success==2); f.allow=false; f.poll(); CHECK(f.failure==1 && f.success==2); f.allow=true;
	p=f.accept(&f.management); f.poll(); f.post(p); for(unsigned i=0;i<12;++i){ f.poll(); } CHECK(f.apiCalls==3); ++f.trust; f.poll(); CHECK(f.failure==2 && f.retired==1 && !listener && f.access.mode()==ManagerMode::Restricted);
}
void testTrustGate(){
	Fixture f; f.trust=0; f.poll(); CHECK(f.access.select(ManagerMode::Secure,true)); f.poll(); CHECK(!listener && !f.port.httpAllowed());
	f.trust=10; f.poll(); CHECK(!listener && f.access.mode()==ManagerMode::Restricted); f.secure();
	++f.trust; f.accept(&f.management,false); f.poll(); CHECK(!listener && f.access.mode()==ManagerMode::Restricted);
	CHECK(f.success==0 && f.failure==0 && f.apiCalls==0);
}
void testFailures(){
	Fixture f; f.secure(); auto* p=f.accept(&f.management); f.poll(); f.get(p);
	for(unsigned i=0;i<12;++i){ f.poll(); } CHECK(!f.token.empty() && f.success==0); closeResult=ERR_MEM; f.drain(p); closeResult=ERR_OK; CHECK(f.failure==1 && f.retired==1);
	p=f.accept(&f.management); f.poll(); f.get(p); for(unsigned i=0;i<12;++i){ f.poll(); } f.changeTrustOnPermit=true; f.poll(); CHECK(f.failure==2 && f.success==0); f.changeTrustOnPermit=false; f.poll(); CHECK(!listener && f.access.mode()==ManagerMode::Restricted);
	f.secure(); p=f.accept(&f.management); f.poll(); f.get(p); for(unsigned i=0;i<12;++i){ f.poll(); } f.available=false; f.poll(); CHECK(f.failure==3 && !listener && f.access.mode()==ManagerMode::Restricted);
	f.available=true; ++f.usb; f.poll(); f.secure(); p=f.accept(&f.management); f.tls.allowHandshake=false; f.now+=100; f.poll(); CHECK(f.failure==3 && f.success==0); f.tls.allowHandshake=true;
	p=f.accept(&f.management); f.poll(); f.get(p); for(unsigned i=0;i<12;++i){ f.poll(); } f.now+=5000; f.poll(); CHECK(f.failure==4 && f.success==0);
}
int main(){ testExchange(); testTrustGate(); testFailures(); std::cout<<"manager lwIP HTTPS exchange tests PASS\n"; }
