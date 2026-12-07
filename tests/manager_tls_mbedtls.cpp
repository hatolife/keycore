#include "manager_tls_mbedtls.hpp"
#include "manager_tls_identity.hpp"
#include "manager_tls_identity_candidate.hpp"
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <algorithm>
#include <deque>
#include <cstring>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
using R=ManagerTlsResult;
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
// 双方向の有限キューで短い送受信とWANTを実際に発生させる。
struct Wire {
	std::deque<unsigned char> a,b;
	struct End { std::deque<unsigned char>& incoming; std::deque<unsigned char>& outgoing; bool stall=false; bool eof=false; unsigned blocked=0; };
	End server{a,b},client{b,a};
	static int send(void* ctx,const unsigned char* data,std::size_t size){
		auto& e=*static_cast<End*>(ctx); if(e.stall || e.outgoing.size()>=97){ ++e.blocked; return MBEDTLS_ERR_SSL_WANT_WRITE; }
		const auto n=std::min(size,std::min<std::size_t>(31,97-e.outgoing.size())); e.outgoing.insert(e.outgoing.end(),data,data+n); return static_cast<int>(n);
	}
	static int recv(void* ctx,unsigned char* data,std::size_t size){
		auto& e=*static_cast<End*>(ctx); if(e.incoming.empty()){ if(e.eof){ return 0; } return MBEDTLS_ERR_SSL_WANT_READ; }
		const auto n=std::min(size,std::min<std::size_t>(29,e.incoming.size())); for(std::size_t i=0;i<n;++i){ data[i]=e.incoming.front(); e.incoming.pop_front(); } return static_cast<int>(n);
	}
};
struct Client {
	mbedtls_ssl_context ssl;
	mbedtls_ssl_config conf;
	Client(Random& random,Wire::End& end,mbedtls_x509_crt& anchor,const char* hostname){
		mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf);
		CHECK(mbedtls_ssl_config_defaults(&conf,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)==0);
		mbedtls_ssl_conf_min_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2); mbedtls_ssl_conf_max_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2);
		mbedtls_ssl_conf_authmode(&conf,MBEDTLS_SSL_VERIFY_REQUIRED); mbedtls_ssl_conf_ca_chain(&conf,&anchor,nullptr); mbedtls_ssl_conf_rng(&conf,mbedtls_ctr_drbg_random,&random.rng);
		CHECK(mbedtls_ssl_setup(&ssl,&conf)==0); CHECK(mbedtls_ssl_set_hostname(&ssl,hostname)==0); mbedtls_ssl_set_bio(&ssl,&end,Wire::send,Wire::recv,nullptr);
	}
	~Client(){ mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&conf); }
	bool step(){ if(mbedtls_ssl_is_handshake_over(&ssl)){ return true; } const int r=mbedtls_ssl_handshake_step(&ssl); return r==0 || r==MBEDTLS_ERR_SSL_WANT_READ || r==MBEDTLS_ERR_SSL_WANT_WRITE; }
};
void start(ManagerTlsMbedTls& server,Identity& identity,Random& rng,Wire& wire){ CHECK(server.start(identity.cert,identity.key,mbedtls_ctr_drbg_random,&rng.rng,&wire.server,Wire::send,Wire::recv)); }
void handshake(ManagerTlsMbedTls& server,Client& client){
	for(unsigned i=0;i<20000 && (!server.established() || !mbedtls_ssl_is_handshake_over(&client.ssl));++i){
		if(!server.established()){ const auto r=server.handshake(); CHECK(r==R::Pending || r==R::Ready); }
		CHECK(client.step());
	}
	CHECK(server.established() && mbedtls_ssl_is_handshake_over(&client.ssl)); CHECK(mbedtls_ssl_get_verify_result(&client.ssl)==0);
}
void reject(Random& rng,Identity& identity,mbedtls_x509_crt& ca,const char* hostname){
	Wire wire; ManagerTlsMbedTls server; Client client(rng,wire.client,ca,hostname); start(server,identity,rng,wire);
	bool failed=false;
	for(unsigned i=0;i<20000 && !failed;++i){ if(!server.established()){ failed=server.handshake()==R::Failed; } if(!failed){ failed=!client.step(); } }
	CHECK(failed && !mbedtls_ssl_is_handshake_over(&client.ssl));
}
void exchange(Random& rng,Identity& identity){
	Wire wire; ManagerTlsMbedTls server; Client client(rng,wire.client,identity.cert,"keycore.test");
	start(server,identity,rng,wire); CHECK(!server.established()); handshake(server,client); CHECK(wire.server.blocked && wire.client.blocked);
	const unsigned char request[]="GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n",response[]="HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nOK";
	unsigned char out[256]{}; std::size_t n=0; int wrote=0; std::size_t received=0;
	for(unsigned i=0;i<1000 && received<sizeof(request);++i){
		if(wrote<=0){ wrote=mbedtls_ssl_write(&client.ssl,request,sizeof(request)); CHECK(wrote==MBEDTLS_ERR_SSL_WANT_WRITE || wrote==MBEDTLS_ERR_SSL_WANT_READ || wrote==static_cast<int>(sizeof(request))); }
		const auto r=server.read(out+received,sizeof(out)-received,n); CHECK(r==R::Pending || r==R::Ready); received+=n;
	}
	CHECK(received==sizeof(request) && !std::memcmp(out,request,received));
	wire.server.stall=true; CHECK(server.write(response,sizeof(response),n)==R::Pending && n==0); wire.server.stall=false;
	bool sent=false; received=0; std::memset(out,0,sizeof(out));
	for(unsigned i=0;i<1000 && received<sizeof(response);++i){
		if(!sent){ const auto r=server.write(response,sizeof(response),n); CHECK(r==R::Pending || (r==R::Ready && n==sizeof(response))); sent=r==R::Ready; }
		const int r=mbedtls_ssl_read(&client.ssl,out+received,sizeof(out)-received); if(r>0){ received+=static_cast<std::size_t>(r); }else{ CHECK(r==MBEDTLS_ERR_SSL_WANT_READ || r==MBEDTLS_ERR_SSL_WANT_WRITE); }
	}
	CHECK(sent && received==sizeof(response) && !std::memcmp(out,response,received));
	wire.server.stall=true; CHECK(server.shutdown()==R::Pending); wire.server.stall=false;
	bool closed=false,notified=false; for(unsigned i=0;i<1000 && !notified;++i){ if(!closed){ const auto r=server.shutdown(); CHECK(r==R::Pending || r==R::Closed); closed=r==R::Closed; } const auto r=mbedtls_ssl_read(&client.ssl,out,sizeof(out)); CHECK(r==MBEDTLS_ERR_SSL_WANT_READ || r==MBEDTLS_ERR_SSL_WANT_WRITE || r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY); notified=r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY; }
	CHECK(closed && notified && !server.established());
}
// 同一ホスト名の別個体証明書でも、登録指紋が異なる場合はTLSを開始しない。
void testIdentityGate(Random& rng,Identity& good,Identity& other){
	ManagerTlsRegistration record{42,1,{}}; CHECK(managerCertificateFingerprint(good.cert,record.fingerprint));
	ManagerTlsIdentityGate gate(42); auto random=mbedtls_ctr_drbg_random;
	CHECK(!gate.activate(record,false,good.cert,good.key,random,&rng.rng) && !gate.trustGeneration());
	auto wrong=record; wrong.device=43; CHECK(!gate.activate(wrong,true,good.cert,good.key,random,&rng.rng));
	CHECK(!gate.activate(record,true,other.cert,other.key,random,&rng.rng) && !gate.activate(record,true,good.cert,other.key,random,&rng.rng));
	CHECK(gate.activate(record,true,good.cert,good.key,random,&rng.rng) && gate.trustGeneration()==1);
	Wire wire; ManagerTlsMbedTls tls; Client client(rng,wire.client,good.cert,"keycore.test");
	CHECK(!gate.start(tls,2,random,&rng.rng,&wire.server,Wire::send,Wire::recv) && gate.trustGeneration()==1);
	CHECK(gate.start(tls,1,random,&rng.rng,&wire.server,Wire::send,Wire::recv)); handshake(tls,client); tls.close();
	gate.revoke(); CHECK(!gate.trustGeneration() && !gate.start(tls,1,random,&rng.rng,&wire.server,Wire::send,Wire::recv));
	CHECK(!gate.activate(record,true,good.cert,good.key,random,&rng.rng)); ++record.revision;
	CHECK(gate.activate(record,true,good.cert,good.key,random,&rng.rng) && gate.trustGeneration()==2);
	// 証明書の差替えを検出した場合は旧世代を失効する。
	good.cert.raw.p[0]^=1; CHECK(!gate.start(tls,2,random,&rng.rng,&wire.server,Wire::send,Wire::recv) && !gate.trustGeneration()); good.cert.raw.p[0]^=1;
	CHECK(!gate.activate(record,true,good.cert,good.key,random,&rng.rng));
}
// 個体鍵を内部生成した非CA証明書を、独立に確認したIP SANと指紋で実TLSへ接続する。
void testGeneratedIdentity(Random& rng){
	const std::array<std::uint8_t,4> ip{{192,168,7,1}}; const char* before="20200101000000"; const char* after="20400101000000";
	ManagerTlsIdentityCandidate first(42),second(43); auto random=mbedtls_ctr_drbg_random;
	CHECK(!first.generateIpv4(ip,before,after,false,random,&rng.rng) && !first.publicCertificate());
	CHECK(!first.generateIpv4(ip,after,before,true,random,&rng.rng) && !first.generateIpv4(ip,"2020",after,true,random,&rng.rng));
	CHECK(!first.generateIpv4(ip,before,after,true,[](void*,unsigned char*,std::size_t){return -1;},nullptr) && !first.publicCertificate());
	CHECK(first.generateIpv4(ip,before,after,true,random,&rng.rng) && second.generateIpv4(ip,before,after,true,random,&rng.rng));
	CHECK(!first.generateIpv4(ip,before,after,true,random,&rng.rng));
	ManagerTlsRegistration record{42,1,{}}; ManagerCertificateFingerprint other{}; CHECK(first.fingerprint(record.fingerprint) && second.fingerprint(other) && record.fingerprint!=other);
	const auto* cert=first.publicCertificate(); CHECK(cert && mbedtls_x509_crt_check_key_usage(cert,MBEDTLS_X509_KU_DIGITAL_SIGNATURE)==0 && mbedtls_x509_crt_check_extended_key_usage(cert,MBEDTLS_OID_SERVER_AUTH,MBEDTLS_OID_SIZE(MBEDTLS_OID_SERVER_AUTH))==0);
	mbedtls_x509_crt anchor; mbedtls_x509_crt_init(&anchor); CHECK(mbedtls_x509_crt_parse_der(&anchor,cert->raw.p,cert->raw.len)==0);
	std::uint32_t flags=0; CHECK(mbedtls_x509_crt_verify(&anchor,&anchor,nullptr,"192.168.7.1",&flags,nullptr,nullptr)==0 && !flags);
	CHECK(mbedtls_x509_crt_verify(&anchor,&anchor,nullptr,"192.168.7.2",&flags,nullptr,nullptr)!=0 && (flags&MBEDTLS_X509_BADCERT_CN_MISMATCH));
	ManagerTlsIdentityGate gate(42); CHECK(!first.activate(gate,record,false,random,&rng.rng) && !second.activate(gate,record,true,random,&rng.rng));
	CHECK(first.activate(gate,record,true,random,&rng.rng)); Wire wire; ManagerTlsMbedTls tls; Client client(rng,wire.client,anchor,"192.168.7.1");
	CHECK(gate.start(tls,1,random,&rng.rng,&wire.server,Wire::send,Wire::recv)); handshake(tls,client); tls.close(); gate.revoke(); mbedtls_x509_crt_free(&anchor);
}
void testInvalidRetry(Random& rng,Identity& identity){
	Wire wire; ManagerTlsMbedTls server; Client client(rng,wire.client,identity.cert,"keycore.test"); start(server,identity,rng,wire); handshake(server,client);
	std::uint8_t a[]={1,2},b[]={1,2}; std::size_t n=0; wire.server.stall=true;
	CHECK(server.write(a,2,n)==R::Pending); CHECK(server.write(b,2,n)==R::Failed && n==0 && !server.established());
}
}
int main(int argc,char** argv){
	CHECK(argc==5); Random rng; Identity good(argv[1],argv[2],rng),other(argv[3],argv[4],rng); Wire wire; ManagerTlsMbedTls server;
	CHECK(!server.start(good.cert,other.key,mbedtls_ctr_drbg_random,&rng.rng,&wire.server,Wire::send,Wire::recv));
	testGeneratedIdentity(rng); testIdentityGate(rng,good,other); exchange(rng,good); reject(rng,good,good.cert,"wrong.test"); reject(rng,good,other.cert,"keycore.test"); testInvalidRetry(rng,good);
	start(server,good,rng,wire); wire.server.eof=true; bool failed=false; for(unsigned i=0;i<100 && !failed;++i){ failed=server.handshake()==R::Failed; } CHECK(failed && !server.established());
	Wire plain; start(server,good,rng,plain); const unsigned char http[]="GET / HTTP/1.1\r\n\r\n"; plain.a.insert(plain.a.end(),http,http+sizeof(http)); failed=false;
	for(unsigned i=0;i<100 && !failed;++i){ failed=server.handshake()==R::Failed; } CHECK(failed && !server.established());
	std::cout<<"manager Mbed TLS server tests PASS\n";
}
