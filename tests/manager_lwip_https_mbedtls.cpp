#include "manager_lwip_https.hpp"
#include "manager_protected_presence.hpp"
#include "runtime.hpp"
#include "manager_secure_approval.hpp"
#include "manager_cm_identity.hpp"
#include <keycore/manager_http_passkey_ui.hpp>
#include <keycore/manager_http_passkey_route.hpp>
#include "manager_http_enrollment.hpp"
#include "manager_tls_mbedtls.hpp"
#include "manager_lwip_identity_service.hpp"
#include "manager_lwip_product_runtime.hpp"
#include "manager_lwip_stored_identity.hpp"
#include "manager_test_clock.hpp"
#include "manager_tls_identity_store_fixture.hpp"
#include "manager_tls_registration_proof.hpp"
#include "manager_http_route.hpp"
#include "manager_http_history_restore.hpp"
#include "manager_http_history_grant.hpp"
#include "manager_history_restore_backup_guard.hpp"
#include "bound_registry_records.hpp"
#include "vault_key.hpp"
#include "manager_vault_snapshot.hpp"
#include <keycore/manager_http_secure_owner_page.hpp>
#include "manager_http_credential_provider.hpp"
#include "manager_http_vault_unlock.hpp"
#include "manager_http_credential_change.hpp"
#include <keycore/manager_http_change_ui.hpp>
#include "manager_owner_record_format.hpp"
#include "manager_vault_mbedtls.hpp"
#include <keycore/manager_http_owner_auth.hpp>
#include <keycore/manager_http_owner_ui.hpp>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <algorithm>
#include <cstdlib>
#include <deque>
#include <iostream>
#include <string>
using namespace keycore;
using namespace keycore_test;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "manager_cm_provider_fixture.hpp"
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
struct CredentialStore {
	// この試験の所有者は登録済み。初期登録での上書きは不可。
	template<class Guard> EnrollmentCommit commitInitial(const InitialOwnerRecord&,Guard){ return EnrollmentCommit::Conflict; }
	RecoverySnapshot record{};
	EnrollmentStoreState initialState(){ return validRecoverySnapshot(record,8)?EnrollmentStoreState::Occupied:EnrollmentStoreState::Unavailable; }
	// TLS結合試験用RAMストア。永続比較交換は別のペアFlash試験で検証する。
	template<class Guard> EnrollmentCommit replaceRecovery(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){
		ManagerOwnerImage a{},b{},c{};
		if(!encodeManagerOwner(a,record,8) || !encodeManagerOwner(b,before,8) || a!=b || !encodeManagerOwner(c,next,8)){ return EnrollmentCommit::Conflict; }
		if(!guard()){ return EnrollmentCommit::Denied; } record=next; return EnrollmentCommit::Saved;
	}
	template<class Guard> EnrollmentCommit reserveRecovery(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){ return replaceRecovery(before,next,guard); }
	template<class Guard> EnrollmentCommit commitRecovery(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){ return replaceRecovery(before,next,guard); }
	template<class Guard> EnrollmentCommit commitChange(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){ return replaceRecovery(before,next,guard); }
	bool loadRecovery(RecoverySnapshot& out){ out=record; return true; }
	bool load(ManagerAttemptRecord& out){ out=record.owner.attempts; return true; }
	bool replace(const ManagerAttemptRecord& before,const ManagerAttemptRecord& next){ if(!(record.owner.attempts==before)){ return false; } record.owner.attempts=next; return true; }
};
struct Fixture {
	Random& rng; Identity& identity; netif management{}; ManagerTlsMbedTls tls;
	ManagerTlsIdentityGate identityGate{1}; ManagerLwipIdentityService identityService{identityGate,mbedtls_ctr_drbg_random,&rng.rng};
	ManagerAccess access{{false,true,false}}; unsigned retired=0,calls=0,success=0,failure=0; std::uint32_t trust=1; cm_test::Clock cmClock; std::uint32_t& now=cmClock.value; bool allow=true;
	std::string token;
	bool secureRoutes=false,changeMode=false; std::uint64_t logical=0;
	CredentialStore store; ManagerOwnerSession owner{access}; ManagerWriteCoordinator coordinator{access,owner}; ManagerSecretLifecycle secrets{access,owner}; VaultMbedTlsAead aead;
	ManagerHttpCredentialProvider<CredentialStore,Fixture> credentials{owner,coordinator,secrets,store,*this,8};
	ManagerHttpOwnerAuth<decltype(credentials)> ownerRoute{access,owner,credentials};
	ManagerHttpVaultUnlock<decltype(credentials),VaultMbedTlsAead> vaultRoute{access,owner,secrets,credentials,aead};
	SecretBuffer<32> originalRecovery;
	ManagerRecovery<CredentialStore,VaultMbedTlsAead> recovery{access,store,aead,8,owner};
	ManagerHttpRecovery<decltype(recovery),CredentialStore,Fixture> recoveryRoute{access,coordinator,secrets,recovery,store,*this,ManagerKdfMin};
	// 試験ごとに固有のMAC鍵と独立した記録領域を使う。実機用アンカーではない。
	IdentityFlash policyFlash;
	IdentityAuth policyAuth;
	IdentityAnchor policyAnchor;
	bool virgin=true,booting=true,blockedPresence=false;
	std::uint32_t bootHold=0;
	struct Virgin { bool& flag; bool operator()() const{ return flag; } };
	using PolicyStore=ss44::FidoPresenceAnchoredStore<256,IdentityFlash,IdentityAuth,IdentityAnchor,Virgin>;
	ManagerOwnerAnchoredLog<16,256,IdentityFlash,IdentityAuth,IdentityAnchor> policyLog{policyFlash,policyAuth,policyAnchor};
	PolicyStore policyStore{policyLog,Virgin{virgin}};
	// WebBoard相当。GPIO読出しだけを模擬し、Master・デバウンス・捕捉・解放を実行する。
	std::array<Action,ss44::KeyCount*ss44::Layers> map{};
	ss44::Master master{map,100,10,30};
	std::uint32_t usb=1;
	bool otherHalf=false,fido=false;
	std::uint32_t usbGeneration() const{ return usb; }
	void capture(std::uint32_t keys){ master.requestLocalCapture(keys); }
	void releaseApproval(){ if(!fido){ master.requestLocalCapture(0); } }
	bool takeApproval(std::uint32_t at,ss44::LocalPhysicalSample& sample){ return master.takeLocalPhysical(at,sample); }
	bool remoteActive(std::uint32_t){ return otherHalf; }
	ss44::ManagerSecureApproval<Fixture> physical{access,owner,coordinator,*this};
	bool scan(std::uint32_t raw){
		physical.beforeScan(now);
		std::size_t row=0;
		master.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ const auto id=ss44::MatrixMap[row*ss44::Cols+c]; return id!=ss44::Absent && (raw&(1u<<id))!=0; },[](std::size_t){});
		master.tick(now);
		const bool accepted=physical.afterScan(now); now+=5; return accepted;
	}
	void hold(){
		map[18]=key(4); map[21]=key(5);
		for(unsigned i=0;i<8;++i){ CHECK(!scan(0)); }
		for(unsigned i=0;i<ss44::ConfigApprovalGesture.holdMs/5+6;++i){ CHECK(!scan(ss44::ConfigApprovalKeys)); }
		CHECK(master.report()==Report{} && !master.reports().front());
	}
	void approve(){
		hold(); unsigned accepted=0;
		for(unsigned i=0;i<8;++i){ accepted+=scan(0); }
		CHECK(accepted==1 && master.report()==Report{} && !master.reports().front());
	}
	bool secureReady(){ return secureRoutes && !booting && allow && trust==1 && !blockedPresence && !fido; }
	std::uint32_t settingKeys(){ return ss44::ConfigApprovalKeys; }
	bool idle(std::uint32_t at){ return secureReady() && master.inputsReleased(at,!otherHalf); }
	bool bootPermitted(){ return booting; }
	void stopPresence(){ blockedPresence=true; }
	static bool acceptPresence(const ss44::FidoPresenceConfig& p){ return p.valid(ss44::ConfigApprovalKeys) && p.withinReservedKeys(ss44::FidoCaptureMask); }
	static bool applyPresence(const ss44::FidoPresenceConfig& p){ return acceptPresence(p) && p.presence.holdMs==1400; }
	bool configureAtBoot(const ss44::FidoPresenceConfig& p){ if(!booting || !blockedPresence || !acceptPresence(p)){ return false; } bootHold=p.presence.holdMs; blockedPresence=false; return true; }
	using Policy=ss44::ManagerProtectedPresence<PolicyStore,Fixture>;
	Policy policy{access,owner,coordinator,policyStore,*this,applyPresence,acceptPresence};
	bool presenceProductReady(){ return policy.ready(); }
	bool cmReady=true;
	bool passkeysProductReady(){ return cmReady && secureReady(); }
	cm_test::Provider provider{cmClock,coordinator};
	ManagerCmSession<cm_test::Provider> cm{access,owner,coordinator,provider};
	ManagerCmIdentity digest;
	using Backend=ManagerCmBackend<cm_test::Provider,cm_test::Clock,ManagerCmIdentity>;
	Backend backend{cm,provider,cmClock,digest};
	ManagerPasskeys<Backend> passkeys{access,owner,coordinator,backend};
	ManagerPasskeyHttpRoute<Backend,decltype(cm)> cmRoute{access,owner,passkeys,cm};
	struct Ui:ManagerHttpPasskeyUi<> { static constexpr bool PresenceEnabled=true; };
	ManagerEnrollment<CredentialStore,VaultMbedTlsAead> enrollment{access,store,aead,8};
	ManagerHttpEnrollment<decltype(enrollment),CredentialStore,Fixture> enrollmentRoute{access,owner,coordinator,enrollment,store,*this,ManagerKdfMin};
	ManagerHttpProductOwnerPage<Fixture,Ui> page{access,*this,enrollmentRoute.route(),ownerRoute.route(),vaultRoute.route(),recoveryRoute.route(),{},cmRoute.route(),{},{},policy.route()};
	ManagerCredentialChange<CredentialStore,VaultMbedTlsAead> change{access,store,aead,8,owner};
	ManagerHttpCredentialChange<CredentialStore,VaultMbedTlsAead,Fixture> changeRoute{access,coordinator,secrets,change,store,*this,ManagerKdfMin};
	ManagerHttpSecureOwnerPage<Fixture,ManagerHttpChangeUi> changePage{access,*this,enrollmentRoute.route(),ownerRoute.route(),vaultRoute.route(),recoveryRoute.route(),{},{},{},{},{},{},changeRoute.route()};
	template<class F> auto selected(F fn){ if(changeMode){ return fn(changePage); } return fn(page); }
	ManagerHttpChannel<> channel{access,"keycore.test","http://keycore.test","https://keycore.test",1024,[](void* ctx,std::uint64_t id){ auto& f=*static_cast<Fixture*>(ctx); ++f.retired; if(f.secureRoutes){ if(f.changeMode){ f.changePage.channelClosed(id); }else{ f.page.channelClosed(id); } f.logical=0; } },this};
	ManagerHttpExchange<> exchange{channel}; ManagerUsbHttp<5120,5120,113> port{access,exchange,&management};
	ManagerLwipHttps<decltype(port),Fixture,ManagerTlsMbedTls,Bio,73> https{port,*this,tls,management};
	Fixture(Random& r,Identity& i,bool secure=false,bool rotate=false):rng(r),identity(i),secureRoutes(secure),changeMode(rotate){
		ManagerTlsRegistration registration{1,1,{}}; CHECK(managerCertificateFingerprint(identity.cert,registration.fingerprint) && identityGate.activate(registration,true,identity.cert,identity.key,mbedtls_ctr_drbg_random,&rng.rng));
		if(secureRoutes){
			CHECK(random(policyAuth.key.data(),policyAuth.key.size()));
			CHECK(policyStore.provisionDefault(settingKeys(),[](){return true;})==OwnerLogWrite::Saved);
			virgin=false;
			CHECK(policy.restoreAtBoot() && !blockedPresence && bootHold==1000);
		}
		booting=false;
		management.ip_addr.addr=1; CHECK(https.sync(1,true) && access.select(ManagerMode::Secure,true)); poll();
		if(secureRoutes){
			for(unsigned n=0;n<4;++n){ CHECK(!scan(0)); }
			CHECK(idle(now));
			auto& record=store.record; record.binding.generation=1; record.binding.vault.fill(0x35); record.owner.attempts=record.owner.recoveryAttempts={1,1,8};
			SecretBuffer<32> wrapping; VaultKeySlots slots; auto random=[&](std::uint8_t* p,std::size_t n){ return this->random(p,n); };
			CHECK(createManagerCredential(record.owner.credential,1,ManagerKdfMin,reinterpret_cast<const std::uint8_t*>("test passphrase"),15,random,&wrapping));
			CHECK(prepareInitialVault(slots,originalRecovery,record.binding,wrapping,aead,random) && encodeVaultSlots(record.owner.keys,slots,record.binding));
		}
	}
	bool connected(const ManagerHttpPeer& p) const{ return allow && trust==1 && p.channel==logical && p.generation==access.generation() && access.mode()==ManagerMode::Secure; }
	bool connected(std::uint64_t c,std::uint32_t g) const{ return allow && trust==1 && c && c==logical && g==access.generation() && access.mode()==ManagerMode::Secure; }
	bool writeReady(){ return true; }
	bool writePermitted(){ return allow && coordinator.activeWritePermitted(now); }
	bool authenticationPermitted(const ManagerHttpPeer& p){ return connected(p) && coordinator.activeWritePermitted(now); }
	std::uint32_t clock() const{ return now; }
	std::uint32_t trustGeneration() const{ return trust; }
	bool startTls(ManagerTlsMbedTls& t,Bio& b,std::uint32_t g){ CHECK(g==trust && g); return identityService.startTls(t,b,g); }
	bool random(std::uint8_t* p,std::size_t n){ return mbedtls_ctr_drbg_random(&rng.rng,p,n)==0; }
	bool render(const ManagerHttpRequest& req,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView* tail){ CHECK(p.transport==ManagerTransport::VerifiedHttps); token=csrf; if(secureRoutes){ if(!selected([&](auto& s){ return s.render(req,p,csrf,out,cap,n,tail); })){ return false; } logical=p.channel; return true; } if(!ManagerHttpResponse::header(ManagerHttpStatus::Ok,token.size(),nullptr,out,cap,n) || token.size()>cap-n){ return false; } std::memcpy(out+n,token.data(),token.size()); n+=token.size(); return true; }
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t time,std::uint8_t* out,std::size_t cap,std::size_t& n){ CHECK(r.post && p.transport==ManagerTransport::VerifiedHttps && cap>=3); ++calls; if(secureRoutes){ return selected([&](auto& s){ return s.api(r,p,time,out,cap,n); }); } std::memcpy(out,"abc",3); n=3; return ManagerHttpStatus::Ok; }
	bool permit(const ManagerHttpPeer& p){ CHECK(p.transport==ManagerTransport::VerifiedHttps); return allow && (!secureRoutes || selected([&](auto& s){ return s.permit(p); })); }
	void responseComplete(std::uint64_t id,bool ok){ if(secureRoutes){ selected([&](auto& s){ s.responseComplete(id,ok); }); } if(ok){ ++success; }else{ ++failure; } }
	void poll(){ https.poll(1,true); if(secureRoutes){ recoveryRoute.advance(); if(changeMode){ changeRoute.advance(); } } }
	void accept(){ CHECK(listener && !::connected && wire.empty() && !inbound && !unacked); ::connected=new tcp_pcb; ingress=&management; CHECK(listener->accept(listener->arg,::connected,ERR_OK)==ERR_OK); ingress=nullptr; }
};
struct Client {
	mbedtls_ssl_context ssl; mbedtls_ssl_config conf;
	template<class F> Client(F& f,mbedtls_x509_crt& anchor,const char* hostname){
		mbedtls_ssl_init(&ssl); mbedtls_ssl_config_init(&conf); CHECK(mbedtls_ssl_config_defaults(&conf,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT)==0);
		mbedtls_ssl_conf_min_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2); mbedtls_ssl_conf_max_tls_version(&conf,MBEDTLS_SSL_VERSION_TLS1_2);
		mbedtls_ssl_conf_authmode(&conf,MBEDTLS_SSL_VERIFY_REQUIRED); mbedtls_ssl_conf_ca_chain(&conf,&anchor,nullptr); mbedtls_ssl_conf_rng(&conf,mbedtls_ctr_drbg_random,&f.rng.rng);
		CHECK(mbedtls_ssl_setup(&ssl,&conf)==0 && mbedtls_ssl_set_hostname(&ssl,hostname)==0); mbedtls_ssl_set_bio(&ssl,&f.management,send,recv,nullptr);
	}
	~Client(){ mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&conf); }
	static int send(void* ctx,const unsigned char* p,std::size_t size){
		auto* management=static_cast<netif*>(ctx); if(!connected){ return MBEDTLS_ERR_SSL_INTERNAL_ERROR; } if(inbound>=64){ ++blocked; return MBEDTLS_ERR_SSL_WANT_WRITE; }
		const auto n=std::min(size,std::min<std::size_t>(31,64-inbound)); pbuf b{nullptr,const_cast<unsigned char*>(p),static_cast<u16_t>(n),static_cast<u16_t>(n)}; auto* pcb=connected; ingress=management;
		const auto r=pcb->recv(pcb->arg,pcb,&b,ERR_OK); ingress=nullptr; if(r!=ERR_OK){ return MBEDTLS_ERR_SSL_INTERNAL_ERROR; } inbound+=n; return static_cast<int>(n);
	}
	static int recv(void*,unsigned char* p,std::size_t size){
		if(wire.empty()){ if(!connected){ return 0; } return MBEDTLS_ERR_SSL_WANT_READ; }
		const auto n=std::min(size,std::min<std::size_t>(29,wire.size())); for(std::size_t i=0;i<n;++i){ p[i]=wire.front(); wire.pop_front(); } unacked+=static_cast<u16_t>(n); if(!holdAck){ releaseAck(); } return static_cast<int>(n);
	}
	static bool pending(int r){ return r==MBEDTLS_ERR_SSL_WANT_READ || r==MBEDTLS_ERR_SSL_WANT_WRITE; }
	bool step(){ if(mbedtls_ssl_is_handshake_over(&ssl)){ return true; } const int r=mbedtls_ssl_handshake_step(&ssl); return r==0 || pending(r); }
};
template<class F> void handshake(F& f,Client& client){
	for(unsigned i=0;i<20000 && (!f.tls.established() || !mbedtls_ssl_is_handshake_over(&client.ssl));++i){ CHECK(client.step()); f.poll(); }
	CHECK(f.tls.established() && mbedtls_ssl_is_handshake_over(&client.ssl) && mbedtls_ssl_get_verify_result(&client.ssl)==0); f.poll();
}
template<class F,class Complete> std::string request(F& f,Client& c,const std::string& req,Complete complete){
	 bool written=false,closed=false; std::string response;
	for(unsigned i=0;i<20000 && (!closed || !complete());++i){
		if(!written){ const int r=mbedtls_ssl_write(&c.ssl,reinterpret_cast<const unsigned char*>(req.data()),req.size()); CHECK(Client::pending(r) || r==static_cast<int>(req.size())); written=r>0; }
		f.poll(); if(!closed){ unsigned char b[101]; const int r=mbedtls_ssl_read(&c.ssl,b,sizeof(b)); if(r>0){ response.append(reinterpret_cast<const char*>(b),static_cast<std::size_t>(r)); }else{ CHECK(Client::pending(r) || r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY); closed=r==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY; } }
	}
	CHECK(written && closed && complete() && !connected); return response;
}
std::string request(Fixture& f,Client& c,const std::string& req){
	const auto before=f.success; return request(f,c,req,[&](){ return f.success==before+1; });
}
void exchange(Random& rng,Identity& identity){
	Fixture f(rng,identity); std::string csrf; f.accept(); { Client c(f,identity.cert,"keycore.test"); handshake(f,c); CHECK(!f.success); const auto resp=request(f,c,"GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n"); CHECK(resp.find("200 OK")!=std::string::npos && resp.size()>=32 && f.token.size()==32 && f.retired==0); csrf=resp.substr(resp.size()-32); CHECK(csrf==f.token); }
	f.accept(); { Client c(f,identity.cert,"keycore.test"); handshake(f,c); const auto resp=request(f,c,"POST /api/v1/test HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nContent-Length: 0\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"); CHECK(resp.substr(resp.size()-3)=="abc" && f.calls==1 && f.success==2 && f.retired==0); }
	CHECK(blocked>0);
}
// 実TLSを跨ぐ同一論理チャネルで、別CM権限と対象再認証・物理承認を要求する。
void testPasskeyTls(Random& rng,Identity& identity){
	for(unsigned scenario=0;scenario<3;++scenario){
		Fixture f(rng,identity,true);
		std::string csrf;
		f.accept();
		{
			Client c(f,identity.cert,"keycore.test"); handshake(f,c);
			CHECK(request(f,c,"GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n").find("200 OK")!=std::string::npos);
			csrf=f.token;
		}
	auto post=[&](const char* path,const std::string& body){ f.accept(); Client c(f,identity.cert,"keycore.test"); handshake(f,c); return request(f,c,std::string("POST /api/v1/")+path+" HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nContent-Length: "+std::to_string(body.size())+"\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"+body); };
		auto body=[](const std::string& reply){
			const auto at=reply.find("\r\n\r\n"); CHECK(reply.find("200 OK")!=std::string::npos && at!=std::string::npos);
			return reply.substr(at+4);
		};
		CHECK(post("passkeys-open","").find("403 Forbidden")!=std::string::npos);
		const auto login=body(post("owner-login-begin",""));
		body(post("owner-authenticate",login+"test passphrase"));
		CHECK(post("passkeys-open","").find("403 Forbidden")!=std::string::npos);
		body(post("passkeys-cm-authenticate","1234"));
		const auto catalog=body(post("passkeys-open","")); CHECK(catalog.size()==16 && catalog[8]==2 && catalog[12]==6);
		const auto selector=catalog.substr(0,8)+std::string(4,'\0');
		const auto display=body(post("passkeys-read",selector));
		CHECK(display.size()==17 && display.find("a.invalid")!=std::string::npos);
		const auto id=body(post("passkeys-delete-prepare",selector+std::string(1,'\1'))); CHECK(id.size()==8);
		const auto attempt=body(post("passkeys-delete-auth-begin",id)); CHECK(attempt.size()==4);
		body(post("owner-authenticate",attempt+"test passphrase"));
		if(scenario!=1){ f.approve(); }
		if(scenario==2){
			f.cmReady=false;
			const char path[]="/api/v1/passkeys-delete-commit";
			ManagerHttpPeer peer{f.logical,f.access.generation(),ManagerTransport::VerifiedHttps,true,100};
			std::uint8_t scratch[64]{}; std::size_t n=0;
			CHECK(f.page.api({true,{path,sizeof(path)-1},{id.data(),id.size()}},peer,f.clock(),scratch,sizeof(scratch),n)==ManagerHttpStatus::Denied);
			CHECK(!n && !f.provider.deletes); continue;
		}
		const auto response=post("passkeys-delete-commit",id);
		CHECK((response.find("200 OK")!=std::string::npos)==(scenario==0));
		CHECK(f.provider.deletes==(scenario==0?1u:0u));
		if(!scenario){
			CHECK(f.provider.count==1 && f.provider.ids[0][0]==3);
			CHECK(post("passkeys-delete-commit",id).find("200 OK")==std::string::npos && f.provider.deletes==1);
			const auto after=body(post("passkeys-open","")); CHECK(after.size()==16 && after[8]==1);
			CHECK(body(post("passkeys-read",after.substr(0,8)+std::string(4,'\0'))).find("b.invalid")!=std::string::npos);
		}
	}
}
// SS44の保護方針を実TLSの別TCP接続で予約・再認証し、配送後だけ模擬Flashへ確定する。
void testPresenceTls(Random& rng,Identity& identity){
	using namespace ss44;
	for(unsigned scenario=0;scenario<3;++scenario){
		Fixture f(rng,identity,true);
		std::string csrf;
		f.accept();
		{
			Client c(f,identity.cert,"keycore.test"); handshake(f,c);
			CHECK(request(f,c,"GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n").find("200 OK")!=std::string::npos);
			csrf=f.token;
		}
	auto post=[&](const char* path,const std::string& body){ f.accept(); Client c(f,identity.cert,"keycore.test"); handshake(f,c); return request(f,c,std::string("POST /api/v1/")+path+" HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nContent-Length: "+std::to_string(body.size())+"\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"+body); };
		auto body=[](const std::string& reply){
			const auto at=reply.find("\r\n\r\n"); CHECK(reply.find("200 OK")!=std::string::npos && at!=std::string::npos);
			return reply.substr(at+4);
		};
		CHECK(post("fido-presence-read","").find("403 Forbidden")!=std::string::npos);
		auto login=body(post("owner-login-begin","")); CHECK(login.size()==4);
		CHECK(post("owner-authenticate",login+"test passphrase").find("200 OK")!=std::string::npos);
		auto record=body(post("fido-presence-read",""));
		FidoPresenceConfig next;
		CHECK(decodeFidoPresence(next,reinterpret_cast<const std::uint8_t*>(record.data()),record.size(),ConfigApprovalKeys));
		CHECK(next.presence.holdMs==1000 && f.policyAnchor.current.revision==1);
		next.presence.holdMs=1400; next.input=FidoInputPolicy::SuppressOnSuccess;
		FidoPresenceRecord data{};
		CHECK(encodeFidoPresence(data,next,ConfigApprovalKeys));
		record.assign(reinterpret_cast<const char*>(data.data()),data.size());
		auto id=body(post("fido-presence-prepare",record)); CHECK(id.size()==8);
		CHECK(post("fido-presence-cancel",id).find("200 OK")!=std::string::npos);
		CHECK(post("fido-presence-commit",id).find("403 Forbidden")!=std::string::npos);
		id=body(post("fido-presence-prepare",record)); CHECK(id.size()==8);
		const auto auth=body(post("fido-presence-auth-begin",id)); CHECK(auth.size()==4);
		CHECK(post("owner-authenticate",auth+"test passphrase").find("200 OK")!=std::string::npos);
		CHECK(body(post("fido-presence-commit",id))==std::string(1,1));
		CHECK(f.policyAnchor.current.revision==1 && f.coordinator.writeActive());
		if(scenario==1){ ++f.trust; }
		if(scenario==2){ f.policyAnchor.result=OwnerAnchorWrite::Uncertain; }
		CHECK(f.policy.advance()==(scenario==0));
		CHECK(!f.coordinator.writeActive() && f.policyAnchor.current.revision==(scenario==0?2u:1u));
		CHECK(f.policy.faulted()==(scenario==2) && f.blockedPresence==(scenario==2));
		if(scenario==0){
			CHECK(f.access.mode()==ManagerMode::Restricted && !f.policy.advance());
			CHECK(f.policyStore.load(next,ConfigApprovalKeys,[](){return true;}));
			CHECK(next.presence.holdMs==1400 && next.input==FidoInputPolicy::SuppressOnSuccess);
			ManagerAccess fresh{{false,true,false}}; ManagerOwnerSession owner{fresh}; ManagerWriteCoordinator coord{fresh,owner};
			Fixture::Policy restored(fresh,owner,coord,f.policyStore,f,Fixture::applyPresence,Fixture::acceptPresence);
			f.booting=true; CHECK(restored.restoreAtBoot() && !f.blockedPresence && f.bootHold==1400);
			CHECK(!restored.restoreAtBoot());
		}
	}
}
void testOwnerVault(Random& rng,Identity& identity){
	Fixture f(rng,identity,true); std::string csrf;
	f.accept(); { Client c(f,identity.cert,"keycore.test"); handshake(f,c); const auto response=request(f,c,"GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n"); const auto split=response.find("\r\n\r\n"); CHECK(split!=std::string::npos && response.size()>5120 && response.find("Content-Length: "+std::to_string(response.size()-split-4)+"\r\n")!=std::string::npos && response.find("owner-enrollment-prepare")!=std::string::npos && response.find(f.token)!=std::string::npos); csrf=f.token; }
	auto post=[&](const char* path,const std::string& body){ f.accept(); Client c(f,identity.cert,"keycore.test"); handshake(f,c); return request(f,c,std::string("POST /api/v1/")+path+" HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nContent-Length: "+std::to_string(body.size())+"\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"+body); };
	auto begin=[&](){ const auto response=post("owner-login-begin",""); CHECK(response.find("200 OK")!=std::string::npos); const auto split=response.find("\r\n\r\n"); CHECK(split!=std::string::npos && response.size()==split+8); return response.substr(split+4); };
	CHECK(post("vault-unlock","test passphrase").find("403 Forbidden")!=std::string::npos);
	CHECK(post("owner-authenticate",begin()+"wrong passphrase").find("403 Forbidden")!=std::string::npos && f.store.record.owner.attempts.remaining==7);
	CHECK(post("owner-authenticate",begin()+"test passphrase").find("200 OK")!=std::string::npos && f.owner.authenticated(f.logical,f.now) && !f.secrets.managerLease(f.logical,f.now));
	CHECK(post("vault-unlock","test passphrase").find("200 OK")!=std::string::npos && f.secrets.managerLease(f.logical,f.now));
	CHECK(post("vault-lock","").find("200 OK")!=std::string::npos && !f.secrets.managerLease(f.logical,f.now) && f.owner.authenticated(f.logical,f.now));
	CHECK(post("vault-unlock","test passphrase").find("200 OK")!=std::string::npos && f.secrets.managerLease(f.logical,f.now));
	const auto channel=f.logical; ++f.trust; f.poll(); CHECK(!f.owner.authenticated(channel,f.now) && !f.secrets.managerLease(channel,f.now) && f.retired==1 && f.access.mode()==ManagerMode::Restricted);
}
// 実TLSの複数TCP交換で復旧の予約・単回トークン配送・新認証を確認する。
void testRecoveryTls(Random& rng,Identity& identity){
	Fixture f(rng,identity,true); std::string csrf;
	f.accept(); { Client c(f,identity.cert,"keycore.test"); handshake(f,c); const auto response=request(f,c,"GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n"); CHECK(response.find("新復旧キー取得")!=std::string::npos); csrf=f.token; }
	auto post=[&](const char* path,const std::string& body){ f.accept(); Client c(f,identity.cert,"keycore.test"); handshake(f,c); return request(f,c,std::string("POST /api/v1/")+path+" HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nContent-Length: "+std::to_string(body.size())+"\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\n\r\n"+body); };
	auto body=[&](const std::string& response,std::size_t n){ CHECK(response.find("200 OK")!=std::string::npos); const auto split=response.find("\r\n\r\n"); CHECK(split!=std::string::npos && response.size()==split+4+n); return response.substr(split+4); };
	auto id=body(post("owner-recovery-prepare",""),8); f.approve();
	const std::string prior(reinterpret_cast<const char*>(f.originalRecovery.data()),32);
	CHECK(body(post("owner-recovery-begin",id+prior+"next passphrase"),1)[0]==1);
	CHECK(body(post("owner-recovery-status",id),1)[0]==5 && f.store.record.owner.recoveryAttempts.remaining==7);
	const auto token=body(post("owner-recovery-token",id),32); CHECK(token!=prior);
	const auto next=body(post("owner-recovery-confirm",id+token),8); CHECK(next!=id); f.approve();
	CHECK(body(post("owner-recovery-commit",next),1)[0]==1 && body(post("owner-recovery-status",next),1)[0]==2);
	CHECK(f.store.record.binding.generation==2 && f.store.record.owner.recoveryAttempts.remaining==8 && !f.owner.authenticated(f.logical,f.now));
	const auto login=body(post("owner-login-begin",""),4); CHECK(post("owner-authenticate",login+"next passphrase").find("200 OK")!=std::string::npos && f.owner.authenticated(f.logical,f.now));
	CHECK(post("vault-unlock","next passphrase").find("200 OK")!=std::string::npos && f.secrets.managerLease(f.logical,f.now));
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
// 所有者機能はテスト専用のルートとし、ページ・ランタイム・TLSは製品実装を使用する。
template<bool Oath,bool Restore> struct ProductUi {
	static constexpr bool OathEnabled=Oath;
	static constexpr bool HistoryRestoreEnabled=Restore;
	static constexpr bool HistoryGrantEnabled=Restore;
	static ManagerUiResult render(const ManagerHttpRequest&,ManagerAccess&,ManagerTransport,bool,std::uint64_t,std::uint32_t,const char* csrf,char* out,std::size_t cap,std::size_t& n,ManagerHttpView*){
		const auto size=std::strlen(csrf);
		if(!ManagerHttpResponse::header(ManagerHttpStatus::Ok,size,nullptr,out,cap,n) || size>cap-n){ return ManagerUiResult::TooSmall; }
		std::memcpy(out+n,csrf,size); n+=size; return ManagerUiResult::Ok;
	}
};
struct ProductRouteProbe {
	ManagerHttpPeer peer{};
	unsigned calls=0,success=0,failure=0,closed=0;
	ManagerHttpRoute route(){
		return {this,[](const ManagerHttpRequest&){ return true; },
			[](void* ctx,const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t,std::uint8_t* out,std::size_t cap,std::size_t& n){
				CHECK(r.post && p.transport==ManagerTransport::VerifiedHttps && cap>=3); auto& route=*static_cast<ProductRouteProbe*>(ctx); ++route.calls; route.peer=p;
				std::memcpy(out,"abc",3); n=3; return ManagerHttpStatus::Ok;
			}, [](void*,const ManagerHttpPeer&,std::uint32_t){ return true; },
			[](void* ctx,std::uint64_t,bool ok,std::uint32_t){ auto& t=*static_cast<ProductRouteProbe*>(ctx); if(ok){ ++t.success; }else{ ++t.failure; } },
			[](void* ctx,std::uint64_t id){ CHECK(id); ++static_cast<ProductRouteProbe*>(ctx)->closed; }};
	}
};
// OATHには実レジストリCodecと用途分離鍵を使用し、保存媒体だけをRAMで代用する。
constexpr std::size_t OathImageBytes=1536;
struct ProductOathStore {
	using Format=VaultSnapshot<OathImageBytes,4>;
	using Records=Format::Records;
	Format format{{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes},{4,OathBindingImage<4>::Bytes}}}};
	SecretBuffer<OathImageBytes> image;
	const SecretBuffer<32>& expected;
	explicit ProductOathStore(const SecretBuffer<32>& key):expected(key){}
	std::uint32_t generation=0;
	unsigned loads=0;
	bool keyMatches(const SecretBuffer<32>& key){ return std::equal(key.data(),key.data()+key.size(),expected.data()); }
	bool decode(Records& out,const SecretBuffer<OathImageBytes>& snapshot){ return format.decode(out,snapshot); }
	template<class A,class Guard> bool load(SecretBuffer<OathImageBytes>& out,std::uint32_t& g,const SecretBuffer<32>& key,A&,Guard guard){
		if(!generation || !keyMatches(key) || !guard()){ return false; }
		++loads; std::copy_n(image.data(),image.size(),out.data()); g=generation; return true;
	}
	template<class A,class R,class Guard> OwnerLogWrite replace(std::uint32_t old,const SecretBuffer<32>& key,const Records& records,A&,R&,Guard guard){
		if(old!=generation){ return OwnerLogWrite::Conflict; }
		if(!keyMatches(key) || !guard() || !format.encode(image,records)){ return OwnerLogWrite::Denied; }
		++generation; return OwnerLogWrite::Saved;
	}
	template<class A,class R,class Guard> OwnerLogWrite provision(const SecretBuffer<32>& key,const Records& records,A& aead,R& rng,Guard guard){
		return generation?OwnerLogWrite::Conflict:replace(0,key,records,aead,rng,guard);
	}
};
struct ProductOathFixture {
	struct Clock { std::uint64_t operator()() const{ return 1; } } clock;
	struct Calculate {
		bool operator()(std::uint8_t,const std::uint8_t*,std::size_t,std::uint64_t,unsigned,std::uint32_t&) const{ CHECK(false); return false; }
	} calculate; // メタデータと予約だけを試験する。コード計算は許容しない。
	struct StorePort {} aead,rng;
	ManagerOwnerSession owner;
	ManagerWriteCoordinator coordinator;
	ManagerSecretLifecycle lifecycle;
	SecretBuffer<32> root,dek;
	OathVaultKey purpose{{{1,2,3,4}},1};
	ProductOathStore store{dek};
	using Registry=OathBoundRegistryRecords<2,4>;
	Registry registry{{0x53533434u,5,44,0x3fffffu}};
	using Service=OathManagerService<OathImageBytes,2,ProductOathStore,StorePort,StorePort,Clock,Calculate,Registry,OathVaultKey>;
	Service service;
	OathManagerHttpRoute<Service,Clock> route;
	explicit ProductOathFixture(ManagerAccess& access):owner(access),coordinator(access,owner),lifecycle(access,owner),service(access,owner,coordinator,lifecycle,store,aead,rng,clock,calculate,registry,purpose),route(access,owner,lifecycle,coordinator,service,clock){}
	void provision(){
		for(std::size_t i=0;i<root.size();++i){ root.data()[i]=static_cast<std::uint8_t>(i+1); }
		CHECK(purpose.derive(dek,root));
		auto permit=[](){ return true; };
		OathRegistryVault<OathImageBytes,2,ProductOathStore,StorePort,StorePort,decltype(permit),Registry> vault(store,dek,aead,rng,permit,registry);
		CHECK(vault.provisionEmpty({{1,2,3,4}})==OwnerLogWrite::Saved);
		SecretBuffer<OathRecordBytes> record;
		auto* p=record.data(); std::memcpy(p,"KCOA",4); p[4]=1; p[5]=static_cast<std::uint8_t>(OathKind::Totp); p[7]=6; p[8]=30; p[10]=20; p[14]=1; p[288]='t'; p[544]=1;
		std::uint64_t id=0; CHECK(vault.insert(1,record,id)==OwnerLogWrite::Saved && id==1 && store.generation==2);
	}
	void unlock(std::uint64_t channel){
		CHECK(lifecycle.unlockManager(channel,[&](){ return static_cast<std::uint32_t>(clock()); },[](){ return true; },[&](SecretBuffer<32>& out){ std::copy_n(root.data(),root.size(),out.data()); return true; }));
	}
};

// 通信の配送境界だけを評価する。暗号文の完全性・実SS44履歴は別の結合試験で検証する。
struct ProductRestoreStore {
	using HistoryPayload=std::array<std::uint8_t,2032>;
	using CommittedEntry=HistoryPayload;
	enum class Result { Idle,Pending,Saved,Unchanged,Denied,Busy,Invalid,StorageError,Aborted,Conflict,CommitUncertain };
	struct ImportPreview {
		struct Entry { HistoryResizeEntry info{}; std::array<std::uint8_t,32> name{}; std::size_t nameLength=0; };
		struct Limits { unsigned history=0,profiles=0; };
		std::array<Entry,1> before{},after{};
		Limits beforeLimits{},afterLimits{};
		std::uint32_t revision=0;
		std::size_t beforeCount=0,afterCount=0,beforeBytes=0,afterBytes=0;
	};
	std::uint32_t current=1;
	std::uint32_t revision() const{ return current; }
	template<class Guard> bool matchesCommittedHistory(const HistoryResizeContext& ctx,const std::array<std::uint8_t,1>& backup,Guard permit){
		return permit() && ctx.revision==current && backup[0]==current;
	}
	unsigned writes=0;
	bool staged=false;
	void cancelHistory(){ staged=false; }
	template<class Guard> HistoryImportStatus prepareHistoryImport(const HistoryResizeContext& ctx,const HistoryPayload& image,std::uint32_t destination,ImportPreview& preview,std::uint64_t& id,Guard permitted){
		CHECK(ctx.revision==current && image[0]==42 && !destination && permitted()); preview.revision=current; id=1; return HistoryImportStatus::Ready;
	}
	template<class Guard> Result confirmHistoryImport(const HistoryResizeContext&,std::uint64_t id,bool confirmed,Guard permitted){
		CHECK(id==1 && confirmed && permitted() && !staged); staged=true; return Result::Pending;
	}
	template<class Guard,class NoApply> Result advanceHistory(Guard permitted,NoApply activate){
		CHECK(staged && !activate().allowed);
		if(!permitted()){ staged=false; return Result::Aborted; }
		staged=false; ++writes; ++current; return Result::Saved;
	}
};
template<class IdentityPort> struct ProductRestoreFixture {
	Random& rng;
	IdentityPort& identity;
	const std::uint32_t trust;
	static constexpr std::uint64_t Device=42;
	ManagerOwnerSession owner;
	ManagerWriteCoordinator coordinator;
	ProductRestoreStore store;
	bool permitWrite=true;
	unsigned permissionChecks=0;
	ManagerHistoryBackupRestore<ProductRestoreStore> restore;
	ManagerHttpHistoryRestore<ProductRestoreStore,ProductRestoreFixture> route;
	ManagerHistoryTransfer transfer;
	ManagerHistoryRestoreBackupGuard<ProductRestoreStore> proof;
	ManagerHttpHistoryGrant<ProductRestoreFixture> grant;
	explicit ProductRestoreFixture(ManagerAccess& access,Random& random,IdentityPort& source):
		rng(random),identity(source),trust(source.trustGeneration()),owner(access),coordinator(access,owner),
		restore(store,access,coordinator,Device),route(restore,access,owner,*this),transfer(access,owner,coordinator,Device),
		proof(store,access,owner,coordinator,Device),grant(transfer,*this){}
	std::uint32_t clock(){ return 1; }
	bool random(std::uint8_t* p,std::size_t n){ return mbedtls_ctr_drbg_random(&rng.rng,p,n)==0; }
	bool trusted(){ return trust && identity.trustGeneration()==trust; }
	bool restoreAllowed(const ManagerHistoryRestoreContext& ctx){
		return proof.allowed(ctx,clock(),[&](){ return trusted(); });
	}
	bool approved(const ManagerHttpPeer& p,HistoryTransferPurpose purpose,std::size_t n,ManagerHistoryRestoreContext& out){
		return purpose==HistoryTransferPurpose::Incoming && n==2032 &&
			proof.transferContext(p,false,clock(),[&](){ return trusted(); },out) && !out.destination && !out.whole;
	}
	template<class Visit> bool decryptSingle(const ManagerHistoryRestoreContext& ctx,const std::uint8_t* bytes,std::size_t size,Visit visit){
		VaultMbedTlsAead aead; ProductRestoreStore::HistoryPayload scratch{};
		const bool ok=transfer.open(ctx,HistoryTransferPurpose::Incoming,bytes,size,scratch,[&](){return clock();},
			[&](const auto& c){return restoreAllowed(c);},aead,visit);
		CHECK(std::all_of(scratch.begin(),scratch.end(),[](auto b){return !b;})); return ok;
	}
};
template<class IdentityPort,bool Oath,bool Restore> struct ProductFixture {
	Random& rng;
	ManagerTlsMbedTls& tls;
	netif management{};
	ManagerAccess access{{false,true,false}};
	ProductRouteProbe enroll,auth,vault,recover;
	ProductOathFixture oath{access};
	IdentityPort& source;
	ProductRestoreFixture<IdentityPort> history{access,rng,source};
	std::uint32_t clock(){ return 1; }
	bool random(std::uint8_t* p,std::size_t n){ return mbedtls_ctr_drbg_random(&rng.rng,p,n)==0; }
	bool secureReady(){ return true; }
	bool oathProductReady(){ return oath.store.generation!=0; }
	bool historyRestoreProductReady(){ return Restore; }
	bool historyGrantReady(){ return Restore && history.trusted(); }
	// Basic経路はこの構成では選択できない。
	bool render(const ManagerHttpRequest&,const ManagerHttpPeer&,const char*,char*,std::size_t,std::size_t&,ManagerHttpView*){ CHECK(false); return false; }
	ManagerHttpStatus api(const ManagerHttpRequest&,const ManagerHttpPeer&,std::uint32_t,std::uint8_t*,std::size_t,std::size_t&){ CHECK(false); return ManagerHttpStatus::Denied; }
	bool permit(const ManagerHttpPeer&){ CHECK(false); return false; }
	void responseComplete(std::uint64_t,bool){ CHECK(false); }
	void channelClosed(std::uint64_t){ CHECK(false); }
	using Page=ManagerHttpProductOwnerPage<ProductFixture,ProductUi<Oath,Restore>>;
	Page page{access,*this,enroll.route(),auth.route(),vault.route(),recover.route(),oath.route.route(),{},{},history.route.route(),{},{},{},history.grant.route()};
	ManagerLwipProductRuntime<ProductFixture,Page,IdentityPort,Bio,5120,5120,113,73> runtime;
	ProductFixture(Random& r,IdentityPort& identity):rng(r),tls(identity.tls()),source(identity),runtime(access,*this,page,identity,management,"keycore.test","http://keycore.test","https://keycore.test",4096){
		management.ip_addr.addr=1; if(Oath){ oath.provision(); } poll(); CHECK(access.select(ManagerMode::Secure,true)); poll(); CHECK(listener);
	}
	void poll(){
		if(Restore){ runtime.pollWithHistoryRestore(1,true,history.route,[&](){ ++history.permissionChecks; return history.permitWrite; }); }
		else{ runtime.poll(1,true); }
	}
	void accept(){ CHECK(listener && !connected && wire.empty() && !inbound && !unacked); connected=new tcp_pcb; ingress=&management; CHECK(listener->accept(listener->arg,connected,ERR_OK)==ERR_OK); ingress=nullptr; }
};
template<bool Oath,bool Restore=false,bool TimeLoss=false> void testStoredProduct(Random& rng,Identity& authority){
	using Store=ManagerTlsIdentityStore<256,IdentityFlash,IdentityAuth,IdentityAnchor,VaultMbedTlsAead>;
	const auto random=mbedtls_ctr_drbg_random; constexpr std::uint64_t device=42;
	ManagerTlsIdentityCandidate generated(device);
	CHECK(generated.generateIpv4({{192,168,7,1}},"20200101000000","20400101000000",true,random,&rng.rng));
	ManagerTlsRegistration record{device,1,{}}; CHECK(generated.fingerprint(record.fingerprint));
	mbedtls_x509_crt ca; mbedtls_x509_crt_init(&ca); const auto& der=generated.publicCertificate()->raw;
	CHECK(mbedtls_x509_crt_parse_der(&ca,der.p,der.len)==0);
	ManagerTlsRegistrationMessage message{}; std::array<std::uint8_t,32> hash{}; std::array<std::uint8_t,72> signature{}; std::size_t sigSize=0;
	CHECK(managerTlsRegistrationMessage(message,record) && mbedtls_sha256(message.data(),message.size(),hash.data(),0)==0 && mbedtls_pk_sign(&authority.key,MBEDTLS_MD_SHA256,hash.data(),hash.size(),signature.data(),signature.size(),&sigSize,random,&rng.rng)==0);
	bool trusted=true;
	auto confirm=[&](const ManagerTlsRegistration& r){ return trusted && verifyManagerTlsRegistration(r,authority.cert.pk,signature.data(),sigSize); };
	auto entropy=[&](std::uint8_t* p,std::size_t n){ return random(&rng.rng,p,n)==0; };
	SecretBuffer<32> protection; IdentityFlash flash; IdentityAuth auth; IdentityAnchor anchor; VaultMbedTlsAead aead;
	CHECK(entropy(protection.data(),protection.size()) && entropy(auth.key.data(),auth.key.size()));
	{ Store::Log log(flash,auth,anchor); Store store(log,aead,device); CHECK(store.registerInitial(generated,record,protection,confirm,[](){ return true; },[](){ return true; },entropy)==OwnerLogWrite::Saved); }
	struct Provisioning {
		decltype(confirm)& verify;
		ManagerTestClock time;
		std::uint32_t timeGeneration(){ return time.current(); }
		bool currentRegistration(const ManagerTlsRegistration& r){ return verify(r); }
		bool storedIdentityAllowed(){ return true; }
	} provisioning{confirm,{}}; CHECK(provisioning.time.sample());
	Store::Log reboot(flash,auth,anchor); Store restored(reboot,aead,device);
	ManagerLwipStoredIdentity<Store,Provisioning> identity(restored,provisioning,device,random,&rng.rng);
	CHECK(identity.restore(record,protection) && identity.trustGeneration()==1);
	ProductFixture<decltype(identity),Oath,Restore> f(rng,identity);
	std::string response;
	f.accept(); { Client client(f,ca,"192.168.7.1"); handshake(f,client);
		response=request(f,client,"GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n",[](){ return !connected; }); }
	const auto split=response.find("\r\n\r\n");
	CHECK(response.find("200 OK")!=std::string::npos && split!=std::string::npos && response.size()==split+4+32);
	const auto messageFor=[&](const char* path,const std::string& body){
		return std::string("POST /api/v1/")+path+" HTTP/1.1\r\nHost: keycore.test\r\nOrigin: https://keycore.test\r\nContent-Length: "+std::to_string(body.size())+"\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+response.substr(split+4)+"\r\n\r\n"+body;
	};
	const auto postDelivered=[&](const char* path,const std::string& body){
		f.accept(); Client client(f,ca,"192.168.7.1"); handshake(f,client); return request(f,client,messageFor(path,body),[](){ return !connected; });
	};
	if(Restore){
		bool revoke=false;
		auto& h=f.history;
		const auto body=[](const std::string& response){
			const auto at=response.find("\r\n\r\n"); CHECK(at!=std::string::npos && response.find("200 OK")!=std::string::npos); return response.substr(at+4);
		};
		std::string input(9,'\0'); input[0]=1; input[8]=static_cast<char>(0xc3);
		CHECK(postDelivered("history-restore-prepare",input).find("403 Forbidden")!=std::string::npos);
		CHECK(postDelivered("owner-login-begin","").find("200 OK")!=std::string::npos);
		const auto channel=f.auth.peer.channel;
		const auto login=h.owner.beginLogin(channel,ManagerTransport::VerifiedHttps,1);
		CHECK(login && h.owner.complete(channel,login,true,1));
		for(unsigned attempt=1;attempt<=3;++attempt){
			const auto beforeWrites=h.store.writes,beforeRevision=h.store.revision(),beforeChecks=h.permissionChecks;
			h.proof.cancel();
			std::string query(16,'\0'); query[0]=1; query[4]=static_cast<char>(beforeRevision); query[12]=static_cast<char>(0xf0); query[13]=7;
			CHECK(postDelivered("history-restore-grant",query).find("403 Forbidden")!=std::string::npos);
			// 認証と退避ファイルの読出しのみ模擬。承認・保存世代・個体信頼・TLS・単回鍵・GCMは実装を通す。
			const auto check=h.proof.beginWhole(f.auth.peer,beforeRevision,false,1);
			CHECK(check && h.owner.complete(channel,check,true,1));
			CHECK(h.proof.verifyWhole(f.auth.peer,[](){return 1;},[&](){return h.trusted();},[&](auto visit){
				return visit(std::array<std::uint8_t,1>{{static_cast<std::uint8_t>(beforeRevision)}});
			}));
			auto grant=body(postDelivered("history-restore-grant",query)); CHECK(grant.size()==96);
			CHECK(grant.compare(1,3,"KRT")==0 && grant[5]==1 && grant[6]==0 && grant[32]==static_cast<char>(beforeRevision));
			input.assign(8+64+2032+16,'\0'); input[0]=static_cast<char>(beforeRevision);
			auto* cipher=reinterpret_cast<std::uint8_t*>(&input[8]); auto* raw=reinterpret_cast<std::uint8_t*>(&grant[0]);
			std::copy_n(raw,64,cipher); ProductRestoreStore::HistoryPayload plain{{42}};
			CHECK(aead.seal(raw+64,raw+52,raw,64,plain.data(),plain.size(),cipher+64,cipher+64+plain.size()));
			mbedtls_platform_zeroize(raw,grant.size()); mbedtls_platform_zeroize(plain.data(),plain.size());
			const auto preview=body(postDelivered("history-restore-prepare",input));
			CHECK(preview.size()==32 && preview.compare(0,4,"KCRP")==0);
			const auto id=preview.substr(8,8);
			const auto proof=body(postDelivered("history-restore-auth-begin",id));
			CHECK(proof.size()==4);
			std::uint32_t proofId=0; for(unsigned i=0;i<4;++i){ proofId|=std::uint32_t(static_cast<unsigned char>(proof[i]))<<(8*i); }
			CHECK(proofId && h.owner.complete(channel,proofId,true,1) && h.coordinator.physical(attempt,1));
			h.permitWrite=attempt!=2;
			revoke=attempt==3;
			f.accept(); { Client c(f,ca,"192.168.7.1"); handshake(f,c);
				CHECK(connected && !unacked && wire.empty());
				connected->sndbuf=512; // HTTPS応答全体を受け取ってもACKを保留できるようにする。
				const auto req=messageFor("history-restore-commit",id);
				bool written=false;
				for(unsigned i=0;i<20000 && !h.restore.writing();++i){
					if(!written){
						const auto n=mbedtls_ssl_write(&c.ssl,reinterpret_cast<const unsigned char*>(req.data()),req.size());
						CHECK(Client::pending(n) || n==static_cast<int>(req.size())); written=n>0;
					}
					f.poll();
				}
				CHECK(written && connected && h.restore.writing() && h.store.staged);
				holdAck=true;
				std::string reply; bool closed=false;
				for(unsigned i=0;i<20000 && !closed;++i){
					unsigned char data[101];
					const auto n=mbedtls_ssl_read(&c.ssl,data,sizeof(data));
					if(n>0){ reply.append(reinterpret_cast<const char*>(data),static_cast<std::size_t>(n)); }
					else{ CHECK(Client::pending(n) || n==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY); closed=n==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY; }
					f.poll();
					CHECK(h.store.writes==beforeWrites && h.store.revision()==beforeRevision && h.permissionChecks==beforeChecks);
					// 模擬TCP窓のため、HTTP本文を読めた時点で最後のACKを止める。
					if(!reply.empty() && reply.back()==1){ break; }
				}
				CHECK(connected && unacked && body(reply)==std::string(1,1));
				if(revoke){ trusted=false; f.poll(); holdAck=false; }
				else{
					holdAck=false; releaseAck();
					for(unsigned i=0;i<20000 && connected;++i){
						f.poll(); if(!closed){ unsigned char data[101]; const auto n=mbedtls_ssl_read(&c.ssl,data,sizeof(data)); CHECK(Client::pending(n) || n==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY); closed=n==MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY; }
					}
					CHECK(closed);
				}
			}
			CHECK(!connected && !h.restore.pending() && !h.store.staged && !h.coordinator.writeActive());
			const unsigned saved=attempt==1?1:0;
			CHECK(h.store.writes==beforeWrites+saved && h.store.revision()==beforeRevision+saved);
			if(revoke){
				CHECK(!listener && !h.owner.sessionId(channel,1) && h.permissionChecks==beforeChecks);
			}else{
				CHECK(h.permissionChecks>beforeChecks && body(postDelivered("history-restore-status",id))==std::string(1,saved?2:8));
			}
		}
		mbedtls_x509_crt_free(&ca);
		return;
	}

	std::string post=messageFor("owner-login-begin","");
	ManagerWriteTarget target{};
	if(Oath){
		const auto forbidden=[&](){ const auto denied=postDelivered("oath-list",""); CHECK(denied.find("403 Forbidden")!=std::string::npos && denied.find("KCOL")==std::string::npos); };
		const auto loads=f.oath.store.loads;
		forbidden(); CHECK(f.oath.store.loads==loads);
		CHECK(postDelivered("owner-login-begin","").find("200 OK")!=std::string::npos && f.auth.calls==1 && f.auth.success==1);
		const auto channel=f.auth.peer.channel;
		// 実オーナーセッションへ合成の認証結果を入れ、OATHルートの認可判定を通す。
		const auto login=f.oath.owner.beginLogin(channel,ManagerTransport::VerifiedHttps,1);
		CHECK(login && f.oath.owner.complete(channel,login,true,1)); forbidden(); CHECK(f.oath.store.loads==loads);
		f.oath.unlock(channel);
		const auto listed=postDelivered("oath-list",""); const auto body=listed.find("\r\n\r\n");
		CHECK(listed.find("200 OK")!=std::string::npos && body!=std::string::npos && listed.compare(body+4,4,"KCOL")==0 && listed.size()>body+9 && listed[body+9]==1 && f.oath.store.loads==loads+1);
		std::string binding(15,'\0'); binding[0]=6; binding[1]=2; binding[5]=1; binding[14]=3; post=messageFor("oath-prepare",binding);
	}

	f.accept(); { Client client(f,ca,"192.168.7.1"); handshake(f,client); bool written=false;
		for(unsigned i=0;i<20000 && !(Oath?target.target!=0:f.auth.calls!=0);++i){
			if(!written){ const auto n=mbedtls_ssl_write(&client.ssl,reinterpret_cast<const unsigned char*>(post.data()),post.size()); CHECK(Client::pending(n) || n==static_cast<int>(post.size())); written=n>0; }
			f.poll(); if(Oath){ target=f.oath.coordinator.physicalTarget(1); }
		}
		CHECK(written && connected && (Oath?target.target!=0:(f.auth.calls==1 && !f.auth.success))); holdAck=true;
		unsigned char out[32]; CHECK(Client::pending(mbedtls_ssl_read(&client.ssl,out,sizeof(out))) && unacked && (Oath || !f.auth.success));
		if(TimeLoss){ ++provisioning.time.revision; }else{ trusted=false; }
		f.poll(); holdAck=false;
		CHECK(!connected && !listener && !identity.trustGeneration() && !identity.tls().established() && f.access.mode()==ManagerMode::Restricted);
		CHECK(f.auth.closed==1 && f.enroll.closed==1 && f.vault.closed==1 && f.recover.closed==1);
		if(Oath){
			CHECK(!f.oath.owner.sessionId(target.channel,1) && !f.oath.lifecycle.managerLease(target.channel,1) && !f.oath.coordinator.cancelReservation(target) && f.oath.store.generation==2);
		}else{ CHECK(f.auth.failure==1 && !f.auth.success); }
	}
	trusted=true; f.poll(); CHECK(!listener && f.auth.failure==(Oath?0u:1u) && f.auth.closed==1 && anchor.current.revision==1 && !identity.restore(record,protection));
	mbedtls_x509_crt_free(&ca);
}

}
// ローカル試験限定。Chromiumで組み立てた要求を同じTLS結合試験の送受信へ渡す。
// 実機・OSの鍵には接続しない。走査はHTTP経路でなく信頼した試験制御からだけ行う。
void changeBrowser(Random& rng,Identity& identity){
	Fixture f(rng,identity,true,true);
	std::string op;
	while(std::cin>>op){
		if(op=="approve"){ f.approve(); std::cout<<"ok\n"<<std::flush; continue; }
		if(op=="finish"){
			CHECK(f.store.record.binding.generation==2 && f.owner.authenticated(f.logical,f.now) && f.secrets.managerLease(f.logical,f.now));
			CHECK(f.store.record.owner.recoveryAttempts.remaining==8 && f.store.record.owner.attempts.remaining==8);
			CHECK(verifyManagerCredential(f.store.record.owner.credential,2,reinterpret_cast<const std::uint8_t*>("test passphrase"),15,nullptr)==ManagerVerifyResult::Mismatch);
			SecretBuffer<32> key,out; VaultKeySlots slots; const auto& record=f.store.record;
			CHECK(decodeVaultSlots(slots,record.binding,record.owner.keys.data(),record.owner.keys.size()));
			CHECK(deriveRecoveryWrappingKey(f.originalRecovery,key) && !unwrapVaultKey(out,slots.recovery,vault_recovery_detail::recoveryBinding(record.binding),key,f.aead));
			std::cout<<"ok\n"<<std::flush; return;
		}
		CHECK(op=="request");
		unsigned size=0; CHECK((std::cin>>size) && size>0 && size<2048 && std::cin.get()=='\n');
		std::string raw(size,'\0'); CHECK(std::cin.read(&raw[0],size));
		f.accept(); Client client(f,identity.cert,"keycore.test"); handshake(f,client);
		auto response=request(f,client,raw);
		std::fill(raw.begin(),raw.end(),'\0');
		std::cout<<response.size()<<'\n'; std::cout.write(response.data(),response.size()); std::cout.flush();
		std::fill(response.begin(),response.end(),'\0');
	}
	CHECK(false);
}
int main(int argc,char** argv){ if(argc==4 && std::string(argv[1])=="--change-ui"){ Random r; Identity identity(argv[2],argv[3],r); changeBrowser(r,identity); return 0; } CHECK(argc==5); Random rng; Identity good(argv[1],argv[2],rng),other(argv[3],argv[4],rng); exchange(rng,good); testOwnerVault(rng,good); testPresenceTls(rng,good); testPasskeyTls(rng,good); testRecoveryTls(rng,good); reject(rng,good,good.cert,"wrong.test"); reject(rng,good,other.cert,"keycore.test"); testDeliveryRevoked(rng,good); testStoredProduct<false>(rng,other); testStoredProduct<true>(rng,other); testStoredProduct<false,true>(rng,other); testStoredProduct<true,false,true>(rng,other); std::cout<<"manager lwIP HTTPS real Mbed TLS tests PASS\n"; }
