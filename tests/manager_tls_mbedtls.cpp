#include "manager_tls_mbedtls.hpp"
#include "manager_client_gate.hpp"
#include "manager_client_exchange.hpp"
#include "manager_client_unlock.hpp"
#include <string>
#include "manager_tls_identity.hpp"
#include "manager_tls_identity_candidate.hpp"
#include "manager_tls_identity_store.hpp"
#include "manager_lwip_stored_identity.hpp"
#include "manager_test_clock.hpp"
#include "manager_tls_registration_proof.hpp"
#include "manager_tls_identity_store_fixture.hpp"
#include <manager_vault_mbedtls.hpp>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <algorithm>
#include <deque>
#include <cstring>
#include <cstdlib>
#include <iostream>
using namespace keycore;
using namespace keycore_test;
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
	Client(Random& random,Wire::End& end,mbedtls_x509_crt& anchor,const char* hostname,Identity* identity=nullptr){
		mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf);
		CHECK(mbedtls_ssl_config_defaults(&conf,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)==0);
		mbedtls_ssl_conf_min_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2); mbedtls_ssl_conf_max_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2);
		mbedtls_ssl_conf_authmode(&conf,MBEDTLS_SSL_VERIFY_REQUIRED); mbedtls_ssl_conf_ca_chain(&conf,&anchor,nullptr); mbedtls_ssl_conf_rng(&conf,mbedtls_ctr_drbg_random,&random.rng);
		if(identity){ CHECK(mbedtls_ssl_conf_own_cert(&conf,&identity->cert,&identity->key)==0); }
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
// 独立登録局署名を検証する。署名鍵はホスト試験でのみ生成する。
void testRegistrationProof(Random& rng,Identity& authority,Identity& other){
	ManagerTlsRegistration record{0x1122334455667788ull,0x01020304,{}}; record.fingerprint.fill(0xab);
	ManagerTlsRegistrationMessage message{}; CHECK(managerTlsRegistrationMessage(message,record));
	const std::uint8_t prefix[]={'K','C','T','R',1,0,0,0,0x88,0x77,0x66,0x55,0x44,0x33,0x22,0x11,4,3,2,1};
	CHECK(std::equal(prefix,prefix+sizeof(prefix),message.begin()) && std::all_of(message.begin()+20,message.end(),[](std::uint8_t b){return b==0xab;}));
	std::array<std::uint8_t,32> hash{}; std::array<std::uint8_t,73> signature{}; std::size_t n=0;
	CHECK(mbedtls_sha256(message.data(),message.size(),hash.data(),0)==0 && mbedtls_pk_sign(&authority.key,MBEDTLS_MD_SHA256,hash.data(),hash.size(),signature.data(),signature.size(),&n,mbedtls_ctr_drbg_random,&rng.rng)==0);
	auto verify=[&](const ManagerTlsRegistration& r){return verifyManagerTlsRegistration(r,authority.cert.pk,signature.data(),n);};
	CHECK(verify(record) && !verifyManagerTlsRegistration(record,other.cert.pk,signature.data(),n));
	auto changed=record; ++changed.device; CHECK(!verify(changed)); changed=record; ++changed.revision; CHECK(!verify(changed)); changed=record; changed.fingerprint[0]^=1; CHECK(!verify(changed));
	changed=record; changed.revision=0; CHECK(!verify(changed)); changed=record; changed.fingerprint.fill(0); CHECK(!verify(changed));
	CHECK(!verifyManagerTlsRegistration(record,authority.cert.pk,nullptr,n) && !verifyManagerTlsRegistration(record,authority.cert.pk,signature.data(),n-1) && !verifyManagerTlsRegistration(record,authority.cert.pk,signature.data(),n+1));
	signature[n-1]^=1; CHECK(!verify(record)); signature[n-1]^=1; CHECK(verify(record));
}
void testIdentityStore(Random& rng,Identity& authority,bool publicFixture=false){
	using Store=ManagerTlsIdentityStore<256,IdentityFlash,IdentityAuth,IdentityAnchor,VaultMbedTlsAead>; using W=OwnerLogWrite;
	CHECK(Store::Log::recordBytes()==1536);
	ManagerTlsIdentityCandidate source(42); auto random=mbedtls_ctr_drbg_random;
	CHECK(source.generateIpv4({{192,168,7,1}},"20200101000000","20400101000000",true,random,&rng.rng));
	ManagerTlsRegistration record{42,1,{}}; CHECK(source.fingerprint(record.fingerprint));
	SecretBuffer<32> protection,wrongKey; CHECK(random(&rng.rng,protection.data(),32)==0 && random(&rng.rng,wrongKey.data(),32)==0);
	IdentityAuth auth; CHECK(random(&rng.rng,auth.key.data(),32)==0); VaultMbedTlsAead aead; IdentityFlash flash; IdentityAnchor anchor;
	bool trusted=true,virgin=true,permitted=true;
	ManagerTlsRegistrationMessage message{}; std::array<std::uint8_t,32> hash{}; std::array<std::uint8_t,72> signature{}; std::size_t sigSize=0;
	CHECK(managerTlsRegistrationMessage(message,record) && mbedtls_sha256(message.data(),message.size(),hash.data(),0)==0 && mbedtls_pk_sign(&authority.key,MBEDTLS_MD_SHA256,hash.data(),hash.size(),signature.data(),signature.size(),&sigSize,random,&rng.rng)==0);
	if(publicFixture){
		// テストで新規生成した公開情報のみ。秘密鍵や保存用平文は渡さない。
		const auto* cert=source.publicCertificate(); CHECK(cert && cert->raw.len<=1024 && sigSize<=72);
		std::cout<<cert->raw.len<<' '<<sigSize<<'\n';
		std::cout.write(reinterpret_cast<const char*>(cert->raw.p),cert->raw.len);
		std::cout.write(reinterpret_cast<const char*>(signature.data()),sigSize);
		std::cout.write(reinterpret_cast<const char*>(message.data()),message.size()); CHECK(std::cout);
		return;
	}
	auto confirm=[&](const ManagerTlsRegistration& r){ return trusted && r.device==record.device && r.revision==record.revision && r.fingerprint==record.fingerprint && verifyManagerTlsRegistration(r,authority.cert.pk,signature.data(),sigSize); };
	auto factory=[&](){ return virgin; }; auto guard=[&](){ return permitted; }; auto entropy=[&](std::uint8_t* p,std::size_t n){ return random(&rng.rng,p,n)==0; };
	Store::Log log(flash,auth,anchor); Store store(log,aead,42);
	auto save=[&](){ return store.registerInitial(source,record,protection,confirm,factory,guard,entropy); };
	trusted=false; CHECK(save()==W::Denied); trusted=true; virgin=false; CHECK(save()==W::Denied); virgin=true; permitted=false; CHECK(save()==W::Denied); permitted=true;
	ManagerTlsIdentityCandidate empty(42); CHECK(!store.restore(empty,record,protection,confirm,guard,random,&rng.rng));
	CHECK(save()==W::Saved && anchor.current.revision==1); CHECK(save()==W::Conflict); virgin=false;
	// 保存画像は証明書DERも含めて暗号化され、平文はFlashへ書き込まない。
	const auto* cert=source.publicCertificate(); CHECK(std::search(flash.banks[0].begin(),flash.banks[0].end(),cert->raw.p,cert->raw.p+cert->raw.len)==flash.banks[0].end());
	Store::Log reboot(flash,auth,anchor); Store restored(reboot,aead,42);
	auto restore=[&](const ManagerTlsRegistration& r,const SecretBuffer<32>& key){ return restored.restore(empty,r,key,confirm,guard,random,&rng.rng); };
	trusted=false; CHECK(!restore(record,protection)); trusted=true; CHECK(!restore(record,wrongKey));
	auto bad=record; ++bad.revision; CHECK(!restore(bad,protection)); bad=record; bad.fingerprint[0]^=1; CHECK(!restore(bad,protection)); bad=record; ++bad.device; CHECK(!restore(bad,protection));
	CHECK(!empty.publicCertificate() && restore(record,protection) && !restore(record,protection));
	ManagerTlsIdentityGate gate(42); CHECK(empty.activate(gate,record,true,random,&rng.rng));
	mbedtls_x509_crt ca; mbedtls_x509_crt_init(&ca); CHECK(mbedtls_x509_crt_parse_der(&ca,cert->raw.p,cert->raw.len)==0);
	Wire wire; ManagerTlsMbedTls tls; Client client(rng,wire.client,ca,"192.168.7.1"); CHECK(gate.start(tls,1,random,&rng.rng,&wire.server,Wire::send,Wire::recv)); handshake(tls,client); tls.close(); gate.revoke();
	// 実Store・署名済みの現用登録・所有するTLSをHTTPS Trustインターフェースで接続する。
	struct Provisioning {
		decltype(confirm)& matches;
		decltype(guard)& permit;
		ManagerTestClock time;
		std::uint32_t timeGeneration(){ return time.current(); }
		bool currentRegistration(const ManagerTlsRegistration& r){ return matches(r); }
		bool storedIdentityAllowed(){ return permit(); }
	} provisioning{confirm,guard,{}};
	struct Bio {
		Wire::End& end;
		static int send(void* p,const unsigned char* bytes,std::size_t n){ return Wire::send(&static_cast<Bio*>(p)->end,bytes,n); }
		static int recv(void* p,unsigned char* bytes,std::size_t n){ return Wire::recv(&static_cast<Bio*>(p)->end,bytes,n); }
	};
	ManagerLwipStoredIdentity<Store,Provisioning> server(restored,provisioning,42,random,&rng.rng);
	Wire boundWire; Bio bio{boundWire.server}; Client boundClient(rng,boundWire.client,ca,"192.168.7.1");
	CHECK(!server.trustGeneration() && !server.startTls(server.tls(),bio,1));
	CHECK(!server.restore(record,protection)); CHECK(provisioning.time.sample());
	CHECK(ManagerTlsMbedTls::certificateCurrent(cert) && !ManagerTlsMbedTls::certificateCurrent(nullptr));
	const auto initial=ca.valid_to; ca.valid_to.year=2000;
	CHECK(!ManagerTlsMbedTls::certificateCurrent(&ca)); ca.valid_to=initial;
	// 失効を一度検出すれば時刻が復帰しても同じ登録を復活させない。
	{
		Provisioning second{confirm,guard,{}}; CHECK(second.time.sample());
		ManagerLwipStoredIdentity<Store,Provisioning> timed(restored,second,42,random,&rng.rng);
		CHECK(timed.restore(record,protection) && timed.trustGeneration()==1);
		second.time.offset+=300000; CHECK(!timed.trustGeneration());
		++second.time.revision; CHECK(second.time.sample() && !timed.trustGeneration());
		unsigned stopped=0; CHECK(!timed.pollTrust([&](){ ++stopped; }));
		CHECK(stopped==1 && !timed.restore(record,protection));
	}
	trusted=false; CHECK(!server.restore(record,protection)); trusted=true;
	permitted=false; CHECK(!server.restore(record,protection)); permitted=true;
	CHECK(!server.restore(record,wrongKey) && !server.trustGeneration());
	CHECK(server.restore(record,protection) && server.trustGeneration()==1 && !server.restore(record,protection));
	CHECK(!server.startTls(tls,bio,1) && !server.startTls(server.tls(),bio,2));
	CHECK(server.startTls(server.tls(),bio,1)); handshake(server.tls(),boundClient);
	trusted=false; CHECK(!server.trustGeneration()); trusted=true;
	CHECK(!server.trustGeneration() && !server.startTls(server.tls(),bio,1));
	unsigned stops=0; CHECK(!server.pollTrust([&](){ CHECK(!server.trustGeneration() && server.tls().established()); ++stops; }));
	CHECK(!server.pollTrust([&](){ ++stops; }));
	CHECK(stops==1 && !server.tls().established() && !server.trustGeneration() && !server.restore(record,protection));
	mbedtls_x509_crt_free(&ca);
	// 保存途中の物理許可・独立登録記録の失効を全確認境界で拒否する。
	virgin=true;
	for(bool registration:{false,true}){
		unsigned total=0;
		for(unsigned cut=0;;++cut){
			IdentityFlash interrupted; IdentityAnchor independent; Store::Log before(interrupted,auth,independent); Store pending(before,aead,42); unsigned calls=0;
			auto alive=[&](){ ++calls; return !cut || calls<cut; };
			auto check=[&](const ManagerTlsRegistration& r){ return confirm(r) && (!registration || alive()); };
			auto permit=[&](){ return registration || alive(); };
			const auto result=pending.registerInitial(source,record,protection,check,factory,permit,entropy);
			if(!cut){ CHECK(result==W::Saved && independent.current.revision==1); total=calls; }
			else{ CHECK(result==W::Denied && !independent.current.revision); }
			if(cut==total){ break; }
		}
	}
	// 復元後の最終確認で失効した場合も鍵候補を破棄する。
	for(unsigned cut=1;cut<=3;++cut){
		ManagerTlsIdentityCandidate rejected(42); unsigned calls=0;
		auto check=[&](const ManagerTlsRegistration& r){return confirm(r) && ++calls<cut;};
		CHECK(!restored.restore(rejected,record,protection,check,guard,random,&rng.rng) && !rejected.publicCertificate());
	}
	// 電源断の代表境界とアンカー確定結果不明。再起動後は独立アンカーが示す状態のみ採用する。
	virgin=true;
	for(std::size_t cut:{0u,1u,255u,256u,511u,512u,1023u,1535u}){
		IdentityFlash interrupted; interrupted.budget=cut; IdentityAnchor independent; Store::Log before(interrupted,auth,independent); Store pending(before,aead,42);
		CHECK(pending.registerInitial(source,record,protection,confirm,factory,guard,entropy)==W::Failed && !independent.current.revision);
		Store::Log after(interrupted,auth,independent); Store boot(after,aead,42); ManagerTlsIdentityCandidate rejected(42); CHECK(!boot.restore(rejected,record,protection,confirm,guard,random,&rng.rng));
	}
	for(bool saved:{false,true}){
		IdentityFlash uncertain; IdentityAnchor independent; independent.result=OwnerAnchorWrite::Uncertain; independent.saved=saved;
		Store::Log before(uncertain,auth,independent); Store pending(before,aead,42); ManagerTlsIdentityCandidate rejected(42);
		CHECK(pending.registerInitial(source,record,protection,confirm,factory,guard,entropy)==W::Uncertain && pending.registerInitial(source,record,protection,confirm,factory,guard,entropy)==W::Uncertain && !pending.restore(rejected,record,protection,confirm,guard,random,&rng.rng));
		Store::Log after(uncertain,auth,independent); Store boot(after,aead,42); CHECK(boot.restore(rejected,record,protection,confirm,guard,random,&rng.rng)==saved);
	}
	// 認証済み領域の破損や初期Flashへの巻戻しは、独立アンカーが現用のままなら拒否する。
	for(bool erase:{false,true}){
		auto corrupted=flash; if(erase){ corrupted.banks[0].fill(0xff); }else{ corrupted.banks[0][100]^=1; }
		Store::Log badLog(corrupted,auth,anchor); Store badStore(badLog,aead,42); ManagerTlsIdentityCandidate rejected(42); CHECK(!badStore.restore(rejected,record,protection,confirm,guard,random,&rng.rng) && !rejected.publicCertificate());
	}
}
// 実相互TLSの証明書検証を登録・対象・解除の認可へ結合する。秘密取得は模擬する。
void testPaired(Random& rng,const std::string& root){
	using Registry=ManagerClientRegistry<2>; using K=ManagerClientResource; using O=ManagerOperation;
	auto path=[&](const char* name,const char* ext){ return root+"/"+name+ext; };
	Identity serverId(path("server",".crt").c_str(),path("server",".key").c_str(),rng),registered(path("registered",".crt").c_str(),path("registered",".key").c_str(),rng),unknown(path("unknown",".crt").c_str(),path("unknown",".key").c_str(),rng),foreign(path("foreign",".crt").c_str(),path("foreign",".key").c_str(),rng);
	mbedtls_x509_crt ca; mbedtls_x509_crt_init(&ca); CHECK(mbedtls_x509_crt_parse_file(&ca,path("ca",".crt").c_str())==0);
	ManagerClientFingerprint fingerprint{}; CHECK(mbedtls_sha256(registered.cert.raw.p,registered.cert.raw.len,fingerprint.data(),0)==0);
	auto image=Registry::initial(); Registry::Image next{}; CHECK(Registry::add(image,fingerprint,K::OtpCode,7,next)); image=next;
	for(auto* identity:{&registered,&unknown,&foreign,static_cast<Identity*>(nullptr)}){
		Wire wire; ManagerTlsMbedTls server; Client client(rng,wire.client,ca,"keycore.test",identity);
		ManagerTlsRegistration registration{42,1,{}}; CHECK(managerCertificateFingerprint(serverId.cert,registration.fingerprint)); ManagerTlsIdentityGate identityGate(42);
		auto begin=[&](bool trustedTime){ return identityGate.startPaired(server,1,ca,trustedTime,mbedtls_ctr_drbg_random,&rng.rng,&wire.server,Wire::send,Wire::recv); };
		CHECK(!begin(true)); CHECK(identityGate.activate(registration,true,serverId.cert,serverId.key,mbedtls_ctr_drbg_random,&rng.rng));
		CHECK(!identityGate.startPaired(server,2,ca,true,mbedtls_ctr_drbg_random,&rng.rng,&wire.server,Wire::send,Wire::recv));
		ManagerClientFingerprint peer{}; CHECK(!begin(false)); CHECK(!server.clientFingerprint(peer)); CHECK(begin(true)); CHECK(!server.clientFingerprint(peer));
		bool failed=false;
		for(unsigned i=0;i<20000 && !failed && (!server.established() || !mbedtls_ssl_is_handshake_over(&client.ssl));++i){ if(!server.established()){ failed=server.handshake()==R::Failed; } if(!failed){ failed=!client.step(); } }
		if(!identity || identity==&foreign){ CHECK(failed && !server.clientFingerprint(peer)); continue; }
		CHECK(!failed && server.established() && mbedtls_ssl_is_handshake_over(&client.ssl) && server.clientFingerprint(peer));
		ManagerAccess access({true,true,true}); CHECK(access.select(ManagerMode::Paired,true)); ManagerClientGate<2> gate(access);
		ManagerClientPeer p{peer,1,access.generation(),ManagerTransport::PairedEncrypted};
		auto live=[&](const ManagerClientPeer& candidate){ ManagerClientFingerprint actual{}; return identityGate.trustGeneration()==1 && server.clientFingerprint(actual) && actual==candidate.fingerprint; };
		auto load=[&](Registry::Image& out){ out=image; return true; };
		auto lease=[](const ManagerClientPeer&,K kind,std::uint64_t id){ return kind==K::OtpCode && id==7?std::uint64_t(1):std::uint64_t(0); };
		CHECK(gate.begin(p,0,live,load)==(identity==&registered));
		if(identity==&registered){
			CHECK(!gate.admit(1,1,O::ReadPassword,7,1,live,load,lease)); CHECK(gate.admit(1,2,O::ReadOtpCode,7,2,live,load,lease)); CHECK(gate.permit(1,2,2,live,load,lease));
			auto saved=image; CHECK(Registry::revoke(image,1,next)); image=next; CHECK(!gate.permit(1,2,3,live,load,lease)); image=saved;
			// 実相互TLSの受信から解除・個別応答の配送までを結合する。取得元の秘密は評価用とする。
			ManagerClientUnlock<2> unlock(access); ManagerClientExchange<2> exchange(access); std::uint32_t tick=10;
			auto now=[&](){ return tick; }; auto approve=[](const ManagerClientPeer&,const ManagerClientScope&){ return true; };
			auto key=[](const ManagerClientScope&,SecretBuffer<32>& out){ std::fill_n(out.data(),out.size(),0xa5); return true; };
			CHECK(unlock.unlock(p,K::OtpCode,7,{1000,5000},now,live,load,approve,key));
			auto currentLease=[&](const ManagerClientPeer& candidate,K kind,std::uint64_t record){ return unlock.lease(candidate,kind,record,tick,live,load); };
			CHECK(exchange.begin(p,tick,{"keycore.test","https://keycore.test","1234567890abcdef1234567890abcdef",16},live,load));
			std::string request="POST /api/v1/paired-otp HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nX-KeyCore-CSRF: 1234567890abcdef1234567890abcdef\r\nContent-Type: application/octet-stream\r\nContent-Length: 16\r\n\r\n";
			for(unsigned v:{1u,7u}){ request.push_back(static_cast<char>(v)); request.append(7,'\0'); }
			using H=ManagerHttpResult; H received=H::Incomplete; int written=0;
			for(unsigned i=0;i<2000 && received==H::Incomplete;++i){
				if(written<=0){ written=mbedtls_ssl_write(&client.ssl,reinterpret_cast<const unsigned char*>(request.data()),request.size()); CHECK(written==MBEDTLS_ERR_SSL_WANT_READ || written==MBEDTLS_ERR_SSL_WANT_WRITE || written==static_cast<int>(request.size())); }
				std::uint8_t chunk[31]; std::size_t n=0; const auto result=server.read(chunk,sizeof(chunk),n); CHECK(result==R::Ready || result==R::Pending);
				if(n){ received=exchange.append(tick,reinterpret_cast<const char*>(chunk),n,live); CHECK(received==H::Incomplete || received==H::Ok); }
			}
			CHECK(received==H::Ok && written==static_cast<int>(request.size()));
			CHECK(exchange.execute(now,live,load,currentLease,[&](O op,std::uint64_t record,std::uint8_t* out,std::size_t cap,std::size_t& n,auto guard){
				return op==O::ReadOtpCode && cap>=6 && unlock.use(p,K::OtpCode,record,currentLease(p,K::OtpCode,record),now,live,load,guard,[&](const SecretBuffer<32>& secret,auto permit){ if(!permit() || secret.data()[0]!=0xa5){ return false; } std::memcpy(out,"123456",6); n=6; return true; });
			}));
			std::string response; using Send=ManagerClientSend;
			auto send=[&](const std::uint8_t* data,std::size_t len,std::size_t& n){ const auto result=server.write(data,len,n); if(result==R::Ready){ return Send::Written; } if(result==R::Pending){ return Send::Pending; } return Send::Failed; };
			wire.server.stall=true; CHECK(exchange.step(now,live,load,currentLease,send)==Send::Pending); wire.server.stall=false;
			for(unsigned i=0;i<2000;++i){
				CHECK(exchange.permitDelivery(now,live,load,currentLease));
				if(!exchange.awaitingDelivery()){ CHECK(exchange.step(now,live,load,currentLease,send)!=Send::Failed); }
				unsigned char chunk[23]; const int n=mbedtls_ssl_read(&client.ssl,chunk,sizeof(chunk));
				if(n>0){ response.append(reinterpret_cast<const char*>(chunk),static_cast<std::size_t>(n)); }else{ CHECK(n==MBEDTLS_ERR_SSL_WANT_READ || n==MBEDTLS_ERR_SSL_WANT_WRITE); }
				if(exchange.awaitingDelivery() && response.size()>=6 && response.substr(response.size()-6)=="123456"){ break; }
			}
			CHECK(response.find("HTTP/1.1 200 OK\r\n")==0 && response.find("Content-Length: 6\r\n")!=std::string::npos && response.substr(response.size()-6)=="123456");
			CHECK(exchange.complete(true,now,live,load,currentLease)); unlock.channelClosed(p.channel); CHECK(!currentLease(p,K::OtpCode,7));
		}
		// 検証後の時刻境界を合成証明書の期間だけで再現。マシンの時計は変更しない。
		CHECK(server.pairedCurrent());
		auto& edge=identity==&registered ? ca.valid_to : serverId.cert.valid_from;
		const auto previous=edge; edge.year=identity==&registered ? 2000 : 9999;
		CHECK(!server.pairedCurrent() && !server.clientFingerprint(peer) && peer==ManagerClientFingerprint{});
		std::uint8_t sample=42; std::size_t count=7;
		CHECK((identity==&registered ? server.write(&sample,1,count) : server.read(&sample,1,count))==R::Failed);
		CHECK(count==0 && !server.established()); edge=previous;
		server.close(); CHECK(!server.clientFingerprint(peer));
	}
	Wire wire; ManagerTlsMbedTls server; Client client(rng,wire.client,ca,"keycore.test"); start(server,serverId,rng,wire); handshake(server,client); CHECK(!server.clientFingerprint(fingerprint));
	mbedtls_x509_crt_free(&ca);
}
void testInvalidRetry(Random& rng,Identity& identity){
	Wire wire; ManagerTlsMbedTls server; Client client(rng,wire.client,identity.cert,"keycore.test"); start(server,identity,rng,wire); handshake(server,client);
	std::uint8_t a[]={1,2},b[]={1,2}; std::size_t n=0; wire.server.stall=true;
	CHECK(server.write(a,2,n)==R::Pending); CHECK(server.write(b,2,n)==R::Failed && n==0 && !server.established());
}
}
int main(int argc,char** argv){
	if(argc==4 && std::string(argv[1])=="--public-registration"){
		Random rng; Identity authority(argv[2],argv[3],rng); testIdentityStore(rng,authority,true); return 0;
	}
	CHECK(argc==5 || argc==6); Random rng; Identity good(argv[1],argv[2],rng),other(argv[3],argv[4],rng); Wire wire; ManagerTlsMbedTls server;
	CHECK(!server.start(good.cert,other.key,mbedtls_ctr_drbg_random,&rng.rng,&wire.server,Wire::send,Wire::recv));
	testRegistrationProof(rng,good,other); testIdentityStore(rng,good); testGeneratedIdentity(rng); testIdentityGate(rng,good,other); exchange(rng,good); reject(rng,good,good.cert,"wrong.test"); reject(rng,good,other.cert,"keycore.test"); testInvalidRetry(rng,good);
	start(server,good,rng,wire); wire.server.eof=true; bool failed=false; for(unsigned i=0;i<100 && !failed;++i){ failed=server.handshake()==R::Failed; } CHECK(failed && !server.established());
	Wire plain; start(server,good,rng,plain); const unsigned char http[]="GET / HTTP/1.1\r\n\r\n"; plain.a.insert(plain.a.end(),http,http+sizeof(http)); failed=false;
	for(unsigned i=0;i<100 && !failed;++i){ failed=server.handshake()==R::Failed; } CHECK(failed && !server.established());
	if(argc==6){ testPaired(rng,argv[5]); }
	std::cout<<"manager Mbed TLS server tests PASS\n";
}
