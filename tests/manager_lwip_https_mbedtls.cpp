#include "manager_lwip_https.hpp"
#include "manager_tls_mbedtls.hpp"
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
netif* ingress=nullptr; tcp_pcb* listener=nullptr; tcp_pcb* connected=nullptr;
std::deque<unsigned char> wire; std::size_t inbound=0; unsigned blocked=0; bool holdAck=false;
u16_t unacked=0;
void releaseAck(){ if(connected && unacked){ auto* p=connected; const auto n=unacked; unacked=0; p->sndbuf+=n; CHECK(p->sent(p->arg,p,n)==ERR_OK); } }
}
netif* ip_current_input_netif(){ return ingress; }
unsigned pbuf_free(pbuf*){ return 1; }
tcp_pcb* tcp_new_ip_type(unsigned){ return new tcp_pcb; }
void tcp_bind_netif(tcp_pcb* p,const netif* n){ p->bound=n; }
err_t tcp_bind(tcp_pcb* p,const ip_addr_t* a,u16_t port){ p->address=*a; p->port=port; return ERR_OK; }
tcp_pcb* tcp_listen_with_backlog_and_err(tcp_pcb* p,unsigned backlog,err_t* err){ CHECK(!listener && backlog==1 && p->port==443); *err=ERR_OK; listener=p; return p; }
void tcp_arg(tcp_pcb* p,void* a){ p->arg=a; }
void tcp_accept(tcp_pcb* p,tcp_accept_fn f){ p->accept=f; }
void tcp_recv(tcp_pcb* p,tcp_recv_fn f){ p->recv=f; }
void tcp_sent(tcp_pcb* p,tcp_sent_fn f){ p->sent=f; }
void tcp_err(tcp_pcb* p,tcp_err_fn f){ p->error=f; }
void tcp_recved(tcp_pcb*,u16_t n){ CHECK(n<=inbound); inbound-=n; }
u16_t tcp_sndbuf(tcp_pcb* p){ return p->sndbuf; }
err_t tcp_write(tcp_pcb* p,const void* data,u16_t n,unsigned flags){ CHECK(p==connected && flags==TCP_WRITE_FLAG_COPY && n<=p->sndbuf); const auto* b=static_cast<const unsigned char*>(data); wire.insert(wire.end(),b,b+n); p->sndbuf-=n; return ERR_OK; }
err_t tcp_output(tcp_pcb*){ return ERR_OK; }
err_t tcp_close(tcp_pcb* p){ if(p==listener){ listener=nullptr; }else{ CHECK(p==connected && wire.empty() && !unacked); connected=nullptr; inbound=0; } delete p; return ERR_OK; }
void tcp_abort(tcp_pcb* p){ if(p==connected){ connected=nullptr; wire.clear(); inbound=unacked=0; } delete p; }
namespace {
using Bio=ManagerLwipTlsBio<MBEDTLS_ERR_SSL_WANT_READ,MBEDTLS_ERR_SSL_WANT_WRITE,MBEDTLS_ERR_SSL_INTERNAL_ERROR,512>;
struct Random {
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context rng;
	Random(){ mbedtls_entropy_init(&entropy); mbedtls_ctr_drbg_init(&rng); CHECK(mbedtls_ctr_drbg_seed(&rng,mbedtls_entropy_func,&entropy,nullptr,0)==0); }
	~Random(){ mbedtls_ctr_drbg_free(&rng); mbedtls_entropy_free(&entropy); }
};
struct Identity {
	mbedtls_x509_crt cert;
	mbedtls_pk_context key;
	Identity(const char* certPath,const char* keyPath,Random& random){ mbedtls_x509_crt_init(&cert); mbedtls_pk_init(&key); CHECK(mbedtls_x509_crt_parse_file(&cert,certPath)==0); CHECK(mbedtls_pk_parse_keyfile(&key,keyPath,nullptr,mbedtls_ctr_drbg_random,&random.rng)==0); }
	~Identity(){ mbedtls_pk_free(&key); mbedtls_x509_crt_free(&cert); }
};
struct Fixture {
	Random& rng; Identity& identity; netif management{}; ManagerTlsMbedTls tls;
	ManagerAccess access{{false,true,false}}; unsigned retired=0,calls=0,success=0,failure=0; std::uint32_t trust=1,now=1; bool allow=true;
	std::string token;
	ManagerHttpChannel<> channel{access,"keycore.test","http://keycore.test","https://keycore.test",1024,[](void* ctx,std::uint64_t){ ++static_cast<Fixture*>(ctx)->retired; },this};
	ManagerHttpExchange<> exchange{channel}; ManagerUsbHttp<5120,5120,113> port{access,exchange,&management};
	ManagerLwipHttps<decltype(port),Fixture,ManagerTlsMbedTls,Bio,73> https{port,*this,tls,management};
	Fixture(Random& r,Identity& i):rng(r),identity(i){ management.ip_addr.addr=1; CHECK(https.sync(1,true) && access.select(ManagerMode::Secure,true)); poll(); }
	std::uint32_t clock() const{ return now; }
	std::uint32_t trustGeneration() const{ return trust; }
	bool startTls(ManagerTlsMbedTls& t,Bio& b,std::uint32_t g){ CHECK(g==trust && g); return t.start(identity.cert,identity.key,mbedtls_ctr_drbg_random,&rng.rng,&b,Bio::send,Bio::recv); }
	bool random(std::uint8_t* p,std::size_t n){ return mbedtls_ctr_drbg_random(&rng.rng,p,n)==0; }
	bool render(const ManagerHttpRequest&,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n){ CHECK(p.transport==ManagerTransport::VerifiedHttps); token=csrf; if(!ManagerHttpResponse::header(ManagerHttpStatus::Ok,token.size(),nullptr,out,cap,n) || token.size()>cap-n){ return false; } std::memcpy(out+n,token.data(),token.size()); n+=token.size(); return true; }
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){ CHECK(r.post && p.transport==ManagerTransport::VerifiedHttps && cap>=3); ++calls; std::memcpy(out,"abc",3); n=3; return ManagerHttpStatus::Ok; }
	bool permit(const ManagerHttpPeer& p){ CHECK(p.transport==ManagerTransport::VerifiedHttps); return allow; }
	void responseComplete(std::uint64_t,bool ok){ if(ok){ ++success; }else{ ++failure; } }
	void poll(){ https.poll(1,true); }
	void accept(){ CHECK(listener && !connected && wire.empty() && !inbound && !unacked); connected=new tcp_pcb; ingress=&management; CHECK(listener->accept(listener->arg,connected,ERR_OK)==ERR_OK); ingress=nullptr; }
};
struct Client {
	mbedtls_ssl_context ssl; mbedtls_ssl_config conf;
	Client(Fixture& f,mbedtls_x509_crt& anchor,const char* hostname){
		mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf); CHECK(mbedtls_ssl_config_defaults(&conf,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)==0);
		mbedtls_ssl_conf_min_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2); mbedtls_ssl_conf_max_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2);
		mbedtls_ssl_conf_authmode(&conf,MBEDTLS_SSL_VERIFY_REQUIRED); mbedtls_ssl_conf_ca_chain(&conf,&anchor,nullptr); mbedtls_ssl_conf_rng(&conf,mbedtls_ctr_drbg_random,&f.rng.rng);
		CHECK(mbedtls_ssl_setup(&ssl,&conf)==0 && mbedtls_ssl_set_hostname(&ssl,hostname)==0); mbedtls_ssl_set_bio(&ssl,&f,send,recv,nullptr);
	}
	~Client(){ mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&conf); }
	static int send(void* ctx,const unsigned char* p,std::size_t size){
		auto& f=*static_cast<Fixture*>(ctx); if(!connected){ return MBEDTLS_ERR_SSL_INTERNAL_ERROR; } if(inbound>=64){ ++blocked; return MBEDTLS_ERR_SSL_WANT_WRITE; }
		const auto n=std::min(size,std::min<std::size_t>(31,64-inbound)); pbuf b{nullptr,const_cast<unsigned char*>(p),static_cast<u16_t>(n),static_cast<u16_t>(n)}; auto* pcb=connected; ingress=&f.management;
		const auto r=pcb->recv(pcb->arg,pcb,&b,ERR_OK); ingress=nullptr; if(r!=ERR_OK){ return MBEDTLS_ERR_SSL_INTERNAL_ERROR; } inbound+=n; return static_cast<int>(n);
	}
	static int recv(void*,unsigned char* p,std::size_t size){
		if(wire.empty()){ if(!connected){ return 0; } return MBEDTLS_ERR_SSL_WANT_READ; }
		const auto n=std::min(size,std::min<std::size_t>(29,wire.size())); for(std::size_t i=0;i<n;++i){ p[i]=wire.front(); wire.pop_front(); } unacked+=static_cast<u16_t>(n); if(!holdAck){ releaseAck(); } return static_cast<int>(n);
	}
	static bool pending(int r){ return r==MBEDTLS_ERR_SSL_WANT_READ || r==MBEDTLS_ERR_SSL_WANT_WRITE; }
	bool step(){ if(mbedtls_ssl_is_handshake_over(&ssl)){ return true; } const int r=mbedtls_ssl_handshake_step(&ssl); return r==0 || pending(r); }
};
void handshake(Fixture& f,Client& client){
	for(unsigned i=0;i<20000 && (!f.tls.established() || !mbedtls_ssl_is_handshake_over(&client.ssl));++i){ CHECK(client.step()); f.poll(); }
	CHECK(f.tls.established() && mbedtls_ssl_is_handshake_over(&client.ssl) && mbedtls_ssl_get_verify_result(&client.ssl)==0); f.poll();
}
std::string request(Fixture& f,Client& c,const std::string& req){
	const auto before=f.success; bool written=false,closed=false; std::string response;
	for(unsigned i=0;i<20000 && (!closed || f.success==before);++i){
		if(!written){ const int r=mbedtls_ssl_write(&c.ssl,reinterpret_cast<const unsigned char*>(req.data()),req.size()); CHECK(Client::pending(r) || r==static_cast<int>(req.size())); written=r>0; }
		f.poll(); if(!closed){ unsigned char b[101]; const int r=mbedtls_ssl_read(&c.ssl,b,sizeof(b)); if(r>0){ response.append(reinterpret_cast<const char*>(b),static_cast<std::size_t>(r)); }else{ CHECK(Client::pending(r) || r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY); closed=r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY; } }
	}
	CHECK(written && closed && f.success==before+1 && !connected); return response;
}
void exchange(Random& rng,Identity& identity){
	Fixture f(rng,identity); std::string csrf; f.accept(); { Client c(f,identity.cert,"keycore.test"); handshake(f,c); CHECK(!f.success); const auto resp=request(f,c,"GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n"); CHECK(resp.find("200 OK")!=std::string::npos && resp.size()>=32 && f.token.size()==32 && f.retired==0); csrf=resp.substr(resp.size()-32); CHECK(csrf==f.token); }
	f.accept(); { Client c(f,identity.cert,"keycore.test"); handshake(f,c); const auto resp=request(f,c,"POST /api/v1/test HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"); CHECK(resp.substr(resp.size()-3)=="abc" && f.calls==1 && f.success==2 && f.retired==0); }
	CHECK(blocked>0);
}
void reject(Random& rng,Identity& identity,mbedtls_x509_crt& anchor,const char* name){
	Fixture f(rng,identity); f.accept(); Client c(f,anchor,name); bool rejected=false;
	for(unsigned i=0;i<20000 && !rejected;++i){ rejected=!c.step(); if(!rejected){ f.poll(); } }
	CHECK(rejected && !mbedtls_ssl_is_handshake_over(&c.ssl) && f.token.empty() && f.calls==0 && f.success==0);
}
void testDeliveryRevoked(Random& rng,Identity& identity){
	Fixture f(rng,identity); f.accept(); Client c(f,identity.cert,"keycore.test"); handshake(f,c);
	const std::string req="GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n"; bool written=false;
	for(unsigned i=0;i<20000 && f.token.empty();++i){ if(!written){ const auto r=mbedtls_ssl_write(&c.ssl,reinterpret_cast<const unsigned char*>(req.data()),req.size()); CHECK(Client::pending(r) || r==static_cast<int>(req.size())); written=r>0; } f.poll(); }
	CHECK(written && !f.token.empty() && f.success==0 && connected); holdAck=true;
	unsigned char out[32]; CHECK(Client::pending(mbedtls_ssl_read(&c.ssl,out,sizeof(out)))); CHECK(unacked && f.success==0);
	++f.trust; f.poll(); holdAck=false; CHECK(!connected && !listener && f.success==0 && f.failure==1 && f.retired==1 && f.access.mode()==ManagerMode::Restricted);
}
}
int main(int argc,char** argv){ CHECK(argc==5); Random rng; Identity good(argv[1],argv[2],rng),other(argv[3],argv[4],rng); exchange(rng,good); reject(rng,good,good.cert,"wrong.test"); reject(rng,good,other.cert,"keycore.test"); testDeliveryRevoked(rng,good); std::cout<<"manager lwIP HTTPS real Mbed TLS tests PASS\n"; }
