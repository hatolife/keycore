#include "manager_lwip_transport.hpp"
#include "manager_tls_mbedtls.hpp"
#include <lwip/init.h>
#include <lwip/timeouts.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace { std::uint32_t ticks=1; }
extern "C" u32_t sys_now(){ return ticks; }
namespace {
using Bio=ManagerLwipTlsBio<MBEDTLS_ERR_SSL_WANT_READ,MBEDTLS_ERR_SSL_WANT_WRITE,MBEDTLS_ERR_SSL_INTERNAL_ERROR>;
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
// 実lwIP内のTCP接続を使用する。ループバック以外の出力は拒否する。
struct Fixture {
	Random& rng; Identity& identity; netif management{}; ManagerTlsMbedTls tls;
	ManagerAccess access{{true,true,false}}; unsigned retired=0,calls=0,success=0,failure=0; std::uint32_t trust=1,usb=1; bool available=true,allow=true;
	std::uint64_t last=0; std::string token;
	ManagerHttpChannel<> channel{access,"keycore.test","http://keycore.test","https://keycore.test",1024,[](void* ctx,std::uint64_t){ ++static_cast<Fixture*>(ctx)->retired; },this};
	ManagerHttpExchange<> exchange{channel}; ManagerUsbHttp<5120,5120,113> port{access,exchange,&management};
	ManagerLwipTransport<decltype(port),Fixture,ManagerTlsMbedTls,Bio,73> transport{port,*this,tls,management};
	Fixture(Random& r,Identity& i):rng(r),identity(i){
		ip4_addr_t ip,mask,gw; IP4_ADDR(&ip,192,168,7,1); IP4_ADDR(&mask,255,255,255,252); IP4_ADDR(&gw,0,0,0,0);
		CHECK(netif_add(&management,&ip,&mask,&gw,nullptr,[](netif* n)->err_t{ n->name[0]='k'; n->name[1]='c'; n->mtu=1500; n->output=[](netif*,pbuf*,const ip4_addr_t*)->err_t{ return ERR_IF; }; return ERR_OK; },ip_input));
		netif_set_up(&management); netif_set_link_up(&management); CHECK(transport.sync(usb,available));
	}
	~Fixture(){ transport.stop(); netif_poll(&management); netif_remove(&management); }
	std::uint32_t clock() const{ return ticks; }
	std::uint32_t trustGeneration() const{ return trust; }
	bool startTls(ManagerTlsMbedTls& t,Bio& b,std::uint32_t g){ CHECK(g==trust && g); return t.start(identity.cert,identity.key,mbedtls_ctr_drbg_random,&rng.rng,&b,Bio::send,Bio::recv); }
	bool random(std::uint8_t* p,std::size_t n){ return mbedtls_ctr_drbg_random(&rng.rng,p,n)==0; }
	ManagerTransport expected() const{ if(access.mode()==ManagerMode::Secure){ return ManagerTransport::VerifiedHttps; } return ManagerTransport::Http; }
	bool render(const ManagerHttpRequest&,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n){ CHECK(p.transport==expected() && p.connection); token=csrf; if(!ManagerHttpResponse::header(ManagerHttpStatus::Ok,token.size(),nullptr,out,cap,n) || token.size()>cap-n){ return false; } std::memcpy(out+n,token.data(),token.size()); n+=token.size(); return true; }
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){ CHECK(r.post && p.transport==expected() && p.connection && cap>=3); ++calls; std::memcpy(out,"abc",3); n=3; return ManagerHttpStatus::Ok; }
	bool permit(const ManagerHttpPeer& p){ return allow && p.transport==expected(); }
	void responseComplete(std::uint64_t id,bool ok){ CHECK(id>last); last=id; if(ok){ ++success; }else{ ++failure; } }
	void poll(){ ++ticks; netif_poll(&management); transport.poll(usb,available); sys_check_timeouts(); netif_poll(&management); }
	void select(ManagerMode m){ CHECK(access.select(m,true)); CHECK(transport.sync(usb,available)); }
};
// TCPの受信コールバックは暗号文をコピーし、TLS処理は外側から呼ぶ。
struct TcpClient {
	Fixture& f; tcp_pcb* pcb=nullptr; std::deque<unsigned char> incoming; bool connected=false,eof=false,failed=false;
	explicit TcpClient(Fixture& fixture,u16_t port):f(fixture){
		pcb=tcp_new_ip_type(IPADDR_TYPE_V4); CHECK(pcb); tcp_bind_netif(pcb,&f.management); CHECK(tcp_bind(pcb,&f.management.ip_addr,0)==ERR_OK);
		tcp_arg(pcb,this); tcp_err(pcb,[](void* ctx,err_t){ auto& c=*static_cast<TcpClient*>(ctx); c.pcb=nullptr; c.failed=true; });
		tcp_recv(pcb,[](void* ctx,tcp_pcb* p,pbuf* b,err_t err)->err_t{
			auto& c=*static_cast<TcpClient*>(ctx); CHECK(p==c.pcb && err==ERR_OK); if(!b){ c.eof=true; return ERR_OK; }
			for(auto* q=b;q;q=q->next){ const auto* data=static_cast<const unsigned char*>(q->payload); c.incoming.insert(c.incoming.end(),data,data+q->len); }
			tcp_recved(p,b->tot_len); pbuf_free(b); return ERR_OK;
		});
		CHECK(tcp_connect(pcb,&f.management.ip_addr,port,[](void* ctx,tcp_pcb* p,err_t err)->err_t{ auto& c=*static_cast<TcpClient*>(ctx); CHECK(p==c.pcb && err==ERR_OK); c.connected=true; tcp_nagle_disable(p); return ERR_OK; })==ERR_OK);
		for(unsigned i=0;i<2000 && !connected && !failed;++i){ f.poll(); }
		CHECK(connected || failed);
	}
	~TcpClient(){ if(pcb){ tcp_arg(pcb,nullptr); tcp_recv(pcb,nullptr); tcp_err(pcb,nullptr); if(!eof || tcp_close(pcb)!=ERR_OK){ tcp_abort(pcb); } pcb=nullptr; } }
	static bool pending(int r){ return r==MBEDTLS_ERR_SSL_WANT_READ || r==MBEDTLS_ERR_SSL_WANT_WRITE; }
	int send(const unsigned char* p,std::size_t size){
		if(!pcb || !connected || eof || failed){ return MBEDTLS_ERR_SSL_INTERNAL_ERROR; }
		const auto n=std::min(size,std::min<std::size_t>(31,tcp_sndbuf(pcb))); if(!n){ return MBEDTLS_ERR_SSL_WANT_WRITE; }
		const auto r=tcp_write(pcb,p,static_cast<u16_t>(n),TCP_WRITE_FLAG_COPY); if(r==ERR_MEM){ return MBEDTLS_ERR_SSL_WANT_WRITE; } if(r!=ERR_OK){ return MBEDTLS_ERR_SSL_INTERNAL_ERROR; }
		CHECK(tcp_output(pcb)==ERR_OK); return static_cast<int>(n);
	}
	int recv(unsigned char* p,std::size_t size){
		if(incoming.empty()){ if(failed){ return MBEDTLS_ERR_SSL_INTERNAL_ERROR; } if(eof){ return 0; } return MBEDTLS_ERR_SSL_WANT_READ; }
		const auto n=std::min(size,std::min<std::size_t>(29,incoming.size())); for(std::size_t i=0;i<n;++i){ p[i]=incoming.front(); incoming.pop_front(); } return static_cast<int>(n);
	}
};
struct TlsClient {
	TcpClient tcp; mbedtls_ssl_context ssl; mbedtls_ssl_config conf;
	TlsClient(Fixture& f,mbedtls_x509_crt& anchor,const char* hostname):tcp(f,443){
		CHECK(tcp.connected); mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf); CHECK(mbedtls_ssl_config_defaults(&conf,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)==0);
		mbedtls_ssl_conf_min_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2); mbedtls_ssl_conf_max_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2);
		mbedtls_ssl_conf_authmode(&conf,MBEDTLS_SSL_VERIFY_REQUIRED); mbedtls_ssl_conf_ca_chain(&conf,&anchor,nullptr); mbedtls_ssl_conf_rng(&conf,mbedtls_ctr_drbg_random,&f.rng.rng);
		CHECK(mbedtls_ssl_setup(&ssl,&conf)==0 && mbedtls_ssl_set_hostname(&ssl,hostname)==0);
		mbedtls_ssl_set_bio(&ssl,&tcp,[](void* ctx,const unsigned char* p,std::size_t n){ return static_cast<TcpClient*>(ctx)->send(p,n); },[](void* ctx,unsigned char* p,std::size_t n){ return static_cast<TcpClient*>(ctx)->recv(p,n); },nullptr);
	}
	~TlsClient(){ mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&conf); }
	bool handshake(){
		auto& f=tcp.f;
		for(unsigned i=0;i<10000;++i){ if(mbedtls_ssl_is_handshake_over(&ssl) && f.tls.established()){ f.poll(); return mbedtls_ssl_get_verify_result(&ssl)==0; } if(!mbedtls_ssl_is_handshake_over(&ssl)){ const int r=mbedtls_ssl_handshake_step(&ssl); if(r!=0 && !TcpClient::pending(r)){ return false; } } f.poll(); }
		return false;
	}
	std::string request(const std::string& req){
		auto& f=tcp.f; const auto before=f.success; bool written=false,closed=false; std::string response;
		for(unsigned i=0;i<10000 && (!closed || f.success==before || !tcp.eof);++i){
			if(!written){ const int r=mbedtls_ssl_write(&ssl,reinterpret_cast<const unsigned char*>(req.data()),req.size()); CHECK(TcpClient::pending(r) || r==static_cast<int>(req.size())); written=r>0; }
			f.poll(); if(!closed){ unsigned char b[101]; const int r=mbedtls_ssl_read(&ssl,b,sizeof(b)); if(r>0){ response.append(reinterpret_cast<const char*>(b),static_cast<std::size_t>(r)); }else{ CHECK(TcpClient::pending(r) || r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY); closed=r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY; } }
		}
		CHECK(written && closed && tcp.eof && f.success==before+1); return response;
	}
};
const std::string Get="GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n";
std::string basicRequest(Fixture& f,const std::string& req){
	TcpClient c(f,80); CHECK(c.connected); const auto before=f.success; std::size_t sent=0; std::string response;
	for(unsigned i=0;i<10000 && (!c.eof || f.success==before);++i){
		if(sent<req.size()){ const auto n=c.send(reinterpret_cast<const unsigned char*>(req.data()+sent),req.size()-sent); CHECK(n>0 || TcpClient::pending(n)); if(n>0){ sent+=static_cast<std::size_t>(n); } }
		f.poll(); unsigned char b[101]; const int r=c.recv(b,sizeof(b)); if(r>0){ response.append(reinterpret_cast<const char*>(b),static_cast<std::size_t>(r)); }else{ CHECK(r==0 || TcpClient::pending(r)); }
	}
	while(!c.incoming.empty()){ response.push_back(static_cast<char>(c.incoming.front())); c.incoming.pop_front(); }
	CHECK(sent==req.size() && c.eof && f.success==before+1); return response;
}
void test(Fixture& f,Identity& other){
	f.select(ManagerMode::Basic); { TcpClient refused(f,443); CHECK(refused.failed && !refused.connected); }
	const auto basic=basicRequest(f,Get); CHECK(basic.find("200 OK")!=std::string::npos && basic.substr(basic.size()-32)==f.token);
	f.select(ManagerMode::Secure); { TcpClient refused(f,80); CHECK(refused.failed && !refused.connected); }
	std::string csrf; { TlsClient c(f,f.identity.cert,"keycore.test"); CHECK(c.handshake()); const auto response=c.request(Get); CHECK(response.find("200 OK")!=std::string::npos && response.substr(response.size()-32)==f.token); csrf=f.token; }
	{ TlsClient c(f,f.identity.cert,"keycore.test"); CHECK(c.handshake()); const auto response=c.request("POST /api/v1/test HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"); CHECK(response.substr(response.size()-3)=="abc" && f.calls==1); }
	{ TlsClient c(f,other.cert,"keycore.test"); CHECK(!c.handshake()); } f.poll();
	{ TlsClient c(f,f.identity.cert,"wrong.test"); CHECK(!c.handshake()); } f.poll();
	{ TlsClient c(f,f.identity.cert,"keycore.test"); CHECK(c.handshake()); ++f.trust; f.poll(); CHECK(f.access.mode()==ManagerMode::Restricted); }
	f.poll(); f.select(ManagerMode::Basic); CHECK(basicRequest(f,Get).find("200 OK")!=std::string::npos);
	f.select(ManagerMode::Secure); { TlsClient c(f,f.identity.cert,"keycore.test"); CHECK(c.handshake()); CHECK(c.request(Get).find("200 OK")!=std::string::npos); }
	CHECK(f.success==5 && f.calls==1);
}
}
int main(int argc,char** argv){ CHECK(argc==5); lwip_init(); Random rng; Identity good(argv[1],argv[2],rng),other(argv[3],argv[4],rng); Fixture f(rng,good); test(f,other); std::cout<<"manager real lwIP/Mbed TLS loopback tests PASS\n"; }
