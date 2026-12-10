#include "manager_lwip_transport.hpp"
#include "manager_lwip_page_service.hpp"
#include "manager_lwip_product_runtime.hpp"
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
tcp_pcb* tcp_listen_with_backlog_and_err(tcp_pcb* p,unsigned backlog,err_t* err){ CHECK(!listener && backlog==1 && (p->port==80 || p->port==443) && p->bound); *err=ERR_OK; listener=p; return p; }
void tcp_accept(tcp_pcb* p,tcp_accept_fn fn){ p->accept=fn; }
struct Fixture {
	ManagerAccess access{{true,true,false}};
	netif management{},other{}; Tls tls; unsigned retired=0,apiCalls=0,success=0,failure=0;
	std::uint32_t now=1,trust=3,usb=1; std::uint64_t previous=0;
	std::string token; bool allow=true,available=true; unsigned rngCounter=0;
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* ctx,std::uint64_t){ ++static_cast<Fixture*>(ctx)->retired; },this};
	ManagerHttpExchange<> exchange{channel}; ManagerUsbHttp<5120,5120,17> port{access,exchange,&management};
	ManagerLwipTransport<decltype(port),Fixture,Tls,Bio,32,100> transport{port,*this,tls,management};
	Fixture(){ management.ip_addr.addr=1; output.clear(); CHECK(transport.sync(usb,available)); }
	std::uint32_t clock() const{ return now; }
	std::uint32_t trustGeneration() const{ return trust; }
	bool startTls(Tls& t,Bio& bio,std::uint32_t generation){ CHECK(generation==trust && generation); t.bio=&bio; return true; }
	bool random(std::uint8_t* p,std::size_t n){ std::memset(p,++rngCounter,n); return true; }
	bool render(const ManagerHttpRequest&,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n){ CHECK(p.transport==expected() && p.usbManagement); token=csrf; return ManagerHttpResponse::header(ManagerHttpStatus::Ok,0,nullptr,out,cap,n); }
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){ CHECK(r.post && p.transport==expected() && cap>=3); ++apiCalls; std::memcpy(out,"abc",3); n=3; return ManagerHttpStatus::Ok; }
	bool permit(const ManagerHttpPeer& p){ CHECK(p.transport==expected()); return allow; }
	void responseComplete(std::uint64_t id,bool ok){ CHECK(id>previous); previous=id; if(ok){ ++success; }else{ ++failure; } }
	void poll(){ transport.poll(usb,available); }
	ManagerTransport expected() const{ return access.mode()==ManagerMode::Secure?ManagerTransport::VerifiedHttps:ManagerTransport::Http; }
	void select(ManagerMode mode,unsigned portNumber){ CHECK(access.select(mode,true)); poll(); CHECK(listener && listener->bound==&management && listener->port==portNumber); }
	tcp_pcb* accept(netif* n,bool ok=true){ CHECK(listener); auto* p=new tcp_pcb; ingress=n; const auto result=listener->accept(listener->arg,p,ERR_OK); ingress=nullptr; CHECK(result==(ok?ERR_OK:ERR_ABRT)); if(!ok){ return nullptr; } return p; }
	void receive(tcp_pcb* p,std::string s){ pbuf b{nullptr,&s[0],static_cast<u16_t>(s.size()),static_cast<u16_t>(s.size())}; ingress=&management; CHECK(p->recv(p->arg,p,&b,ERR_OK)==ERR_OK); ingress=nullptr; }
	void ack(tcp_pcb* p){ const auto n=static_cast<u16_t>(64-p->sndbuf); if(n){ p->sndbuf+=n; CHECK(p->sent(p->arg,p,n)==ERR_OK); } }
	void drain(tcp_pcb* p){ const auto before=success+failure; for(unsigned i=0;i<1000 && success+failure==before;++i){ ack(p); poll(); } CHECK(success+failure==before+1); }
	void get(tcp_pcb* p){ receive(p,"GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n"); }
	void post(tcp_pcb* p,const std::string& csrf){ const std::string origin=expected()==ManagerTransport::VerifiedHttps?"https":"http"; receive(p,"POST /api/v1/test HTTP/1.1\r\nHost: keycore.local\r\nOrigin: "+origin+"://keycore.local\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"); }
};
void testSwitch(){
	Fixture f; CHECK(!listener); f.select(ManagerMode::Basic,80); f.accept(&f.other,false);
	auto* p=f.accept(&f.management); f.get(p); f.drain(p); CHECK(f.success==1 && f.failure==0 && f.retired==0); const auto old=f.token;
	p=f.accept(&f.management); f.post(p,old); f.poll(); CHECK(f.apiCalls==1 && f.success==1);
	CHECK(f.access.select(ManagerMode::Secure,true)); f.accept(&f.management,false); f.poll(); CHECK(listener && listener->port==443 && f.failure==1 && f.retired==1);
	p=f.accept(&f.management); f.poll(); f.get(p); f.drain(p); CHECK(f.success==2 && f.token!=old && f.retired==1);
	p=f.accept(&f.management); f.poll(); f.post(p,old); f.drain(p); CHECK(f.failure==2 && f.apiCalls==1 && f.success==2);
	p=f.accept(&f.management); f.poll(); f.post(p,f.token); f.drain(p); CHECK(f.success==3 && f.apiCalls==2);
	p=f.accept(&f.management); f.poll(); f.post(p,f.token); for(unsigned i=0;i<12;++i){ f.poll(); } CHECK(f.apiCalls==3 && f.success==3);
	f.select(ManagerMode::Basic,80); CHECK(f.failure==3 && f.retired==2);
	p=f.accept(&f.management); f.get(p); f.drain(p); CHECK(f.success==4 && f.previous==7);
}
void testBasicDelivery(){
	Fixture f; f.select(ManagerMode::Basic,80); auto* p=f.accept(&f.management); f.get(p);
	closeResult=ERR_MEM; f.drain(p); closeResult=ERR_OK; CHECK(f.success==0 && f.failure==1 && f.retired==1);
	p=f.accept(&f.management); std::string invalid="BAD / HTTP/1.1\r\n\r\n"; pbuf b{nullptr,&invalid[0],static_cast<u16_t>(invalid.size()),static_cast<u16_t>(invalid.size())}; ingress=&f.management; CHECK(p->recv(p->arg,p,&b,ERR_OK)==ERR_ABRT); ingress=nullptr;
	CHECK(f.failure==1); f.accept(&f.management,false); f.poll(); CHECK(f.failure==2); p=f.accept(&f.management); f.get(p); f.drain(p); CHECK(f.success==1 && f.failure==2);
}
void testRevocation(){
	Fixture f; f.select(ManagerMode::Secure,443); auto* p=f.accept(&f.management); f.poll(); f.get(p); f.drain(p); CHECK(f.success==1);
	f.trust=0; f.accept(&f.management,false); f.poll(); CHECK(!listener && f.retired==1 && f.access.mode()==ManagerMode::Restricted);
	CHECK(f.access.select(ManagerMode::Secure,true)); f.poll(); CHECK(!listener); f.select(ManagerMode::Basic,80);
	p=f.accept(&f.management); f.get(p); f.poll(); f.management.ip_addr.addr=2; f.poll(); CHECK(!listener && f.failure==1 && f.retired==2 && f.access.mode()==ManagerMode::Restricted);
	f.trust=9; f.poll(); f.select(ManagerMode::Secure,443); p=f.accept(&f.management); f.poll(); f.get(p); for(unsigned i=0;i<12;++i){ f.poll(); }
	f.available=false; f.poll(); CHECK(!listener && f.failure==2 && f.access.mode()==ManagerMode::Restricted); f.available=true; ++f.usb; f.poll(); CHECK(!listener);
	f.select(ManagerMode::Basic,80); p=f.accept(&f.management); f.get(p); f.drain(p); CHECK(f.success==2);
}
// 実HTTP Routerと共通チャネルを用い、切替時の通知が旧ページだけに届くことを確認する。
struct PageProbe {
	ManagerAccess& access; ManagerTransport transport; unsigned rendered=0,called=0,success=0,failure=0,closed=0,randomized=0;
	std::uint32_t now=1; std::string token;
	const ManagerHttpRoute routes[1]{}; ManagerHttpRouter<1> router{access,routes};
	PageProbe(ManagerAccess& a,ManagerTransport t):access(a),transport(t){}
	std::uint32_t clock(){ return now; }
	bool random(std::uint8_t* p,std::size_t n){ ++randomized; std::memset(p,transport==ManagerTransport::Http?1:2,n); return true; }
	bool render(const ManagerHttpRequest&,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView*){ CHECK(p.transport==transport && router.beginUi(p)); ++rendered; token=csrf; return ManagerHttpResponse::header(ManagerHttpStatus::Ok,0,nullptr,out,cap,n); }
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t time,std::uint8_t* out,std::size_t cap,std::size_t& n){ CHECK(p.transport==transport); ++called; return router.dispatch(r,p,time,out,cap,n); }
	bool permit(const ManagerHttpPeer& p){ CHECK(p.transport==transport); return router.permit(p,now); }
	void responseComplete(std::uint64_t id,bool ok){ if(router.responseComplete(id,ok,now)){ ++success; }else{ ++failure; } }
	void channelClosed(std::uint64_t id){ ++closed; router.channelClosed(id,now); }
};
struct TrustProbe {
	std::uint32_t generation=1; unsigned starts=0;
	std::uint32_t trustGeneration() const{ return generation; }
	bool startTls(Tls& t,Bio& bio,std::uint32_t g){ CHECK(g && g==generation); ++starts; t.bio=&bio; return true; }
};
void testPageService(){
	ManagerAccess access({true,true,false}); PageProbe basic{access,ManagerTransport::Http},secure{access,ManagerTransport::VerifiedHttps}; TrustProbe trust;
	using Service=ManagerLwipPageService<PageProbe,PageProbe,TrustProbe>; Service service(access,basic,secure,trust);
	netif management{}; management.ip_addr.addr=1; Tls tls;
	ManagerHttpChannel<> channel{access,"keycore.local","http://keycore.local","https://keycore.local",1024,[](void* ctx,std::uint64_t id){ static_cast<Service*>(ctx)->channelClosed(id); },&service};
	ManagerHttpExchange<> exchange(channel); ManagerUsbHttp<> port(access,exchange,&management);
	ManagerLwipTransport<decltype(port),Service,Tls,Bio,32,100> transport(port,service,tls,management);
	auto poll=[&](){ transport.poll(1,true); }; poll(); CHECK(!listener);
	auto select=[&](ManagerMode mode,unsigned number){ CHECK(access.select(mode,true)); poll(); CHECK(listener && listener->port==number); };
	auto receive=[&](tcp_pcb* p,const std::string& s){ pbuf b{nullptr,const_cast<char*>(s.data()),static_cast<u16_t>(s.size()),static_cast<u16_t>(s.size())}; ingress=&management; CHECK(p->recv(p->arg,p,&b,ERR_OK)==ERR_OK); ingress=nullptr; };
	auto accept=[&](){ auto* p=new tcp_pcb; ingress=&management; CHECK(listener->accept(listener->arg,p,ERR_OK)==ERR_OK); ingress=nullptr; return p; };
	auto drain=[&](tcp_pcb* p,PageProbe& page){ const auto count=page.success; for(unsigned i=0;i<1000 && page.success==count;++i){ const auto n=static_cast<u16_t>(64-p->sndbuf); if(n){ p->sndbuf+=n; CHECK(p->sent(p->arg,p,n)==ERR_OK); } poll(); } CHECK(page.success==count+1); };
	const std::string get="GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n";
	select(ManagerMode::Basic,80); auto* p=accept(); receive(p,get); drain(p,basic); CHECK(basic.rendered==1 && basic.randomized==1 && !secure.rendered && !secure.randomized);
	const auto post="POST /api/v1/test HTTP/1.1\r\nHost: keycore.local\r\nOrigin: http://keycore.local\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+basic.token+"\r\n\r\n";
	p=accept(); receive(p,post); poll(); CHECK(basic.called==1);
	select(ManagerMode::Secure,443); CHECK(basic.closed==1 && !secure.closed && !secure.failure);
	p=accept(); poll(); receive(p,get); drain(p,secure); CHECK(secure.rendered==1 && secure.randomized==1 && trust.starts==1);
	service.responseComplete(1,true); service.channelClosed(1); CHECK(secure.success==1 && !secure.failure && !secure.closed);
	// 信頼世代変更直後、同期前でも旧Secure応答を許可しない。
	p=accept(); poll(); const auto securePost="POST /api/v1/test HTTP/1.1\r\nHost: keycore.local\r\nOrigin: https://keycore.local\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+secure.token+"\r\n\r\n";
	receive(p,securePost); for(unsigned i=0;i<12;++i){ poll(); } CHECK(secure.called==1);
	ManagerHttpPeer old{2,access.generation(),ManagerTransport::VerifiedHttps,true,4}; CHECK(service.permit(old)); ++trust.generation; CHECK(!service.permit(old)); poll(); CHECK(!listener && access.mode()==ManagerMode::Restricted && secure.closed==1 && basic.closed==1);
	select(ManagerMode::Basic,80); p=accept(); receive(p,get); drain(p,basic); CHECK(basic.rendered==2 && secure.rendered==1);
}
// 製品用の構成でチャネル終了通知・TLS解放・遅延復元の順序を確認する。
struct RuntimePage:PageProbe {
	static constexpr bool ProductPage=true;
	ManagerHttpPeer peer{};
	bool restoreReady=true;
	using PageProbe::PageProbe;
	bool render(const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail){
		peer=p; return PageProbe::render(r,p,csrf,out,cap,n,tail);
	}
	bool permitsDeferredHistoryRestore(const ManagerHttpPeer& p){ return restoreReady && p.channel==peer.channel && p.generation==peer.generation; }
};
struct RuntimeIdentity:TrustProbe {
	Tls owned;
	RuntimePage& secure;
	bool active=true;
	unsigned releases=0;
	explicit RuntimeIdentity(RuntimePage& page):secure(page){}
	Tls& tls(){ return owned; }
	template<class Stop> void revoke(Stop stop){
		generation=0; stop();
		CHECK(!listener && !owned.established() && (releases || secure.closed==1));
		active=false; ++releases;
	}
	template<class Stop> bool pollTrust(Stop stop){
		if(!generation && active){ revoke(stop); }
		return generation!=0;
	}
};
struct RuntimeRestore {
	RuntimePage& page;
	unsigned granted=0;
	template<class Permit> void advanceVerified(Permit permit){ if(permit(page.peer)){ ++granted; } }
};
void testProductRuntime(){
	ManagerAccess access({true,true,false}); RuntimePage basic{access,ManagerTransport::Http},secure{access,ManagerTransport::VerifiedHttps}; RuntimeIdentity identity(secure);
	netif management{}; management.ip_addr.addr=1;
	RuntimeRestore restore{secure};
	using Runtime=ManagerLwipProductRuntime<RuntimePage,RuntimePage,RuntimeIdentity,Bio>;
	Runtime runtime(access,basic,secure,identity,management,"keycore.local","http://keycore.local","https://keycore.local",1024);
	runtime.poll(1,true); CHECK(!listener);
	CHECK(access.select(ManagerMode::Secure,true)); runtime.poll(1,true); CHECK(listener && listener->port==443);
	auto* p=new tcp_pcb; ingress=&management; CHECK(listener->accept(listener->arg,p,ERR_OK)==ERR_OK); ingress=nullptr;
	runtime.poll(1,true); CHECK(identity.starts==1 && identity.owned.established());
	std::string get="GET / HTTP/1.1\r\nHost: keycore.local\r\n\r\n";
	pbuf b{nullptr,&get[0],static_cast<u16_t>(get.size()),static_cast<u16_t>(get.size())};
	ingress=&management; CHECK(p->recv(p->arg,p,&b,ERR_OK)==ERR_OK); ingress=nullptr;
	for(unsigned i=0;i<1000 && !secure.success;++i){
		const auto n=static_cast<u16_t>(64-p->sndbuf); if(n){ p->sndbuf+=n; CHECK(p->sent(p->arg,p,n)==ERR_OK); } runtime.poll(1,true);
	}
	CHECK(secure.success==1 && secure.closed==0 && basic.rendered==0);
	runtime.pollWithHistoryRestore(1,true,restore,[](){ return false; }); CHECK(!restore.granted);
	runtime.pollWithHistoryRestore(1,true,restore,[](){ return true; }); CHECK(restore.granted==1);
	p=new tcp_pcb; ingress=&management; CHECK(listener->accept(listener->arg,p,ERR_OK)==ERR_OK); ingress=nullptr;
	runtime.poll(1,true); CHECK(identity.owned.established());
	runtime.pollWithHistoryRestore(1,true,restore,[&](){ identity.generation=0; return true; });
	CHECK(!listener && identity.releases==1 && secure.closed==1 && basic.closed==0 && restore.granted==1);
	CHECK(access.mode()==ManagerMode::Restricted); runtime.poll(1,true); CHECK(!listener && identity.releases==1);
	CHECK(access.select(ManagerMode::Basic,true)); runtime.poll(1,true); CHECK(listener && listener->port==80);
	runtime.stop(); CHECK(!listener && secure.closed==1);
}
int main(){ testSwitch(); testBasicDelivery(); testRevocation(); testPageService(); testProductRuntime(); std::cout<<"manager lwIP transport switch tests PASS\n"; }
