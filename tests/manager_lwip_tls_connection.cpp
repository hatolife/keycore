#include "manager_lwip_tls_connection.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace { netif* ingress=nullptr; unsigned freed=0,aborts=0,closes=0,received=0; err_t outputResult=ERR_OK,closeResult=ERR_OK; }
netif* ip_current_input_netif(){ return ingress; }
unsigned pbuf_free(pbuf* p){ unsigned n=0; while(p){ ++n; p=p->next; } freed+=n; return n; }
void tcp_arg(tcp_pcb* pcb,void* arg){ pcb->arg=arg; }
void tcp_recv(tcp_pcb* pcb,tcp_recv_fn fn){ pcb->recv=fn; }
void tcp_sent(tcp_pcb* pcb,tcp_sent_fn fn){ pcb->sent=fn; }
void tcp_err(tcp_pcb* pcb,tcp_err_fn fn){ pcb->error=fn; }
void tcp_recved(tcp_pcb*,u16_t n){ received+=n; }
u16_t tcp_sndbuf(tcp_pcb* pcb){ return pcb->sndbuf; }
err_t tcp_write(tcp_pcb* pcb,const void*,u16_t n,unsigned flags){ CHECK(flags==TCP_WRITE_FLAG_COPY && n<=pcb->sndbuf); pcb->sndbuf-=n; return ERR_OK; }
err_t tcp_output(tcp_pcb*){ return outputResult; }
err_t tcp_close(tcp_pcb* pcb){ CHECK(!pcb->arg && !pcb->recv && !pcb->sent && !pcb->error); if(closeResult==ERR_OK){ ++closes; delete pcb; } return closeResult; }
void tcp_abort(tcp_pcb* pcb){ ++aborts; CHECK(!pcb->arg && !pcb->recv && !pcb->sent && !pcb->error); delete pcb; }
using Bio=ManagerLwipTlsBio<-2,-3,-4,8>;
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
struct Fixture {
	netif management{},other{}; Tls tls; ManagerTlsLinkEpoch epoch{1,2,3}; unsigned done=0; bool graceful=false; std::uint32_t now=1;
	ManagerLwipTlsConnection<Tls,Bio,10> connection{tls,management,[](void* ctx,bool ok){ auto& f=*static_cast<Fixture*>(ctx); ++f.done; f.graceful=ok; },this};
	tcp_pcb* accept(netif* n,bool ok=true){ auto* pcb=new tcp_pcb; ingress=n; const bool accepted=connection.accept(pcb,epoch,now,[](Tls& t,Bio& b){ t.bio=&b; return true; }); ingress=nullptr; CHECK(accepted==ok); if(!accepted){ delete pcb; return nullptr; } return pcb; }
	Result poll(){ return connection.poll(epoch,now); }
	bool authorized(){ return connection.authorized(epoch,now); }
	void ack(tcp_pcb* pcb,u16_t n){ pcb->sndbuf+=n; CHECK(pcb->sent(pcb->arg,pcb,n)==ERR_OK); }
	err_t recv(tcp_pcb* pcb,pbuf* p,netif* n){ ingress=n; const auto r=pcb->recv(pcb->arg,pcb,p,ERR_OK); ingress=nullptr; return r; }
};
void testDelivery(){
	Fixture f; f.accept(&f.other,false); auto* pcb=f.accept(&f.management); f.accept(&f.management,false); CHECK(!f.authorized() && f.connection.active()); CHECK(f.poll()==Result::Ready && f.authorized());
	std::uint8_t input[6]={1,2,3,4,5,6},extra[4]={7,8,9,10},out[8]{}; pbuf a{nullptr,input,6,6},b{nullptr,extra,4,4};
	const auto freedBefore=freed,receivedBefore=received; CHECK(f.recv(pcb,&a,&f.management)==ERR_OK); CHECK(f.recv(pcb,&b,&f.management)==ERR_MEM && freed==freedBefore+1 && received==receivedBefore);
	std::size_t count=0; CHECK(f.connection.read(f.epoch,f.now,out,4,count)==Result::Ready && count==4 && received==receivedBefore+4); CHECK(f.recv(pcb,&b,nullptr)==ERR_OK); CHECK(f.connection.read(f.epoch,f.now,out,8,count)==Result::Ready && count==6 && out[0]==5 && out[5]==10);
	pcb->sndbuf=2; CHECK(f.connection.write(f.epoch,f.now,input,6,count)==Result::Ready && count==2); CHECK(f.connection.shutdown(f.epoch,f.now)==Result::Pending && f.done==0); f.ack(pcb,2);
	CHECK(f.poll()==Result::Pending && f.done==0 && !f.authorized()); f.ack(pcb,1); CHECK(f.poll()==Result::Closed && f.done==1 && f.graceful && !f.connection.active()); f.connection.abort(); CHECK(f.done==1);
}
void testInvalidation(){
	Fixture f; auto* pcb=f.accept(&f.management); f.tls.allowHandshake=false; CHECK(f.poll()==Result::Pending); f.now+=10; CHECK(f.poll()==Result::Failed && f.done==1 && !f.graceful);
	f.tls.allowHandshake=true; pcb=f.accept(&f.management); CHECK(f.poll()==Result::Ready); ++f.epoch.trust; CHECK(!f.authorized() && f.done==2);
	pcb=f.accept(&f.management); CHECK(f.poll()==Result::Ready); f.tls.ready=false; CHECK(!f.authorized() && !f.connection.active() && f.done==3);
	pcb=f.accept(&f.management); CHECK(f.poll()==Result::Ready); f.management.link=false; CHECK(f.poll()==Result::Failed && f.done==4); f.management.link=true;
	pcb=f.accept(&f.management); CHECK(f.poll()==Result::Ready); std::uint8_t data=1; pbuf p{nullptr,&data,1,1}; CHECK(f.recv(pcb,&p,&f.other)==ERR_ABRT && f.done==5);
	pcb=f.accept(&f.management); const auto error=pcb->error; auto* ctx=pcb->arg; delete pcb; error(ctx,ERR_ABRT); CHECK(f.done==6 && !f.connection.active());
	pcb=f.accept(&f.management); CHECK(f.poll()==Result::Ready); outputResult=ERR_VAL; CHECK(f.poll()==Result::Failed && f.done==7); outputResult=ERR_OK;
	pcb=f.accept(&f.management); CHECK(f.poll()==Result::Ready); CHECK(f.connection.shutdown(f.epoch,f.now)==Result::Pending); f.ack(pcb,1); closeResult=ERR_MEM; CHECK(f.poll()==Result::Failed && f.done==8 && !f.graceful); closeResult=ERR_OK;
	pcb=f.accept(&f.management); CHECK(f.poll()==Result::Ready); CHECK(f.connection.shutdown(f.epoch,f.now)==Result::Pending); f.now+=10; CHECK(f.poll()==Result::Failed && f.done==9 && !f.graceful);
}
int main(){ testDelivery(); testInvalidation(); CHECK(closes==1 && aborts==8); std::cout<<"manager lwIP TLS connection tests PASS\n"; }
