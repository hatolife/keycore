#include "environment.hpp"
#ifdef KEYCORE_TEST_ANCHOR_TLS
#include "anchor.hpp"
#else
#include "../../keycore/platform/rp2350/vault_owner_log.hpp"
#endif

namespace {
using Result=ManagerTlsResult;
using Resource=ManagerClientResource;
using Registry=ManagerClientRegistry<2>;
using Anchor=IndependentAnchor<Remote>;
using Vault=LargeVault<Flash,Anchor,Random>;
using Port=VaultPassword<2,Vault>;
using Peer=ManagerClientPeer;
using Scope=ManagerClientScope;

struct Client {
	Random rng;
	Identity identity;
	mbedtls_ssl_config config;
	mbedtls_ssl_context ssl;
	Client(Input& input,Link& bio,DeviceKeys* keys):rng(input.entropy[1]){
		Key scalar;
		std::copy_n(input.client.scalar,32,scalar.data());
		mbedtls_platform_zeroize(input.client.scalar,32);
		if(keys){
			DeviceKeys::TlsImage sealed;
			const VaultDataBinding target{{{6}},1,1};
			REQUIRE(keys->protect(sealed,target,scalar,rng));
			scalar.clear();
			REQUIRE(keys->recover(scalar,target,sealed));
		}
		identity.load(input.ca,input.client.certificate,scalar,rng);
		mbedtls_ssl_config_init(&config);
		mbedtls_ssl_init(&ssl);
		TLS_CHECK(mbedtls_ssl_config_defaults(&config,MBEDTLS_SSL_IS_CLIENT,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT));
		mbedtls_ssl_conf_authmode(&config,MBEDTLS_SSL_VERIFY_REQUIRED);
		mbedtls_ssl_conf_ca_chain(&config,&identity.ca,nullptr);
		mbedtls_ssl_conf_rng(&config,mbedtls_ctr_drbg_random,&rng.ctx);
		TLS_CHECK(mbedtls_ssl_conf_own_cert(&config,&identity.cert,&identity.key));
		TLS_CHECK(mbedtls_ssl_setup(&ssl,&config));
		TLS_CHECK(mbedtls_ssl_set_hostname(&ssl,"keycore.test"));
		mbedtls_ssl_set_bio(&ssl,&bio,Link::send,Link::recv,nullptr);
	}
	~Client(){ mbedtls_ssl_free(&ssl); mbedtls_ssl_config_free(&config); }
	bool step(){
		if(!mbedtls_ssl_is_handshake_over(&ssl)){
			const int rc=mbedtls_ssl_handshake_step(&ssl);
			if(rc!=MBEDTLS_ERR_SSL_WANT_READ && rc!=MBEDTLS_ERR_SSL_WANT_WRITE){ TLS_CHECK(rc); }
		}
		return mbedtls_ssl_is_handshake_over(&ssl) && !mbedtls_ssl_get_verify_result(&ssl);
	}
};
Queue toClient{},toServer{};
alignas(Client) Byte clientSpace[sizeof(Client)];
#ifndef KEYCORE_TEST_ANCHOR_TLS
// 所有者の確定記録と保管庫のデータは独立した模擬Flash・アンカーを使う。
__attribute__((section(".owner_flash"))) Byte ownerMemory[2*Sector];
using OwnerFlash=TestFlash<2,ownerMemory>;
using Owner=VaultOwnerLog<OwnerFlash,Remote>;
alignas(Owner) Byte ownerSpace[sizeof(Owner)];
struct Approval {
	const Peer expected;
	bool used=false;
	bool valid(const Peer& p,const Scope& scope,const VaultDataBinding& target) const{
		return p.channel==expected.channel && p.fingerprint==expected.fingerprint && p.generation==expected.generation &&
			scope.client==1 && scope.registration==1 && scope.resource==Resource::Password && scope.record==7 &&
			target.vault==AnchorId{{3}} && target.generation==2 && target.record==7;
	}
	bool consume(const Peer& p,const Scope& s,const VaultDataBinding& target){
		if(used || !valid(p,s,target)){ return false; }
		used=true;
		return true;
	}
};
alignas(Vault) Byte vaultSpace[sizeof(Vault)];
void serve(ManagerTlsMbedTls& tls,Client& client,const ManagerClientFingerprint& registered,DeviceKeys& keys,Random& rng){
	ManagerClientFingerprint fingerprint;
	REQUIRE(tls.clientFingerprint(fingerprint) && fingerprint==registered);
	Registry::Image image;
	REQUIRE(Registry::add(Registry::initial(),registered,Resource::Password,7,image));
	ManagerAccess access({true,true,true});
	REQUIRE(access.select(ManagerMode::Paired,true));
	const Peer peer{fingerprint,1,access.generation(),ManagerTransport::PairedEncrypted};
	auto now=[](){ return ++elapsed; };
	auto live=[&](const Peer& p){ ManagerClientFingerprint fp; return tls.clientFingerprint(fp) && fp==p.fingerprint; };
	auto load=[&](Registry::Image& out){ out=image; return true; };
	ManagerClientGate<2> gate(access);
	REQUIRE(gate.begin(peer,now(),live,load));
	Remote remote;
	Flash flash;
	const AnchorScope scope{{{1}},{{2}},1,1,AnchorPurpose::Vault};
	Anchor anchor(remote,scope,{{3}});
	Vault& vault=*new(vaultSpace) Vault(flash,anchor,rng,keys,{{3}},scope);
	auto guard=[](){ return true; };
	Key password,expected;
	OwnerFlash ownerFlash;
	Remote ownerRemote;
	AnchorScope ownerScope{{{1}},{{2}},1,2,AnchorPurpose::Owner};
	REQUIRE(rng(password.data(),32) && rng(expected.data(),32));
	{
		Owner& initial=*new(ownerSpace) Owner(ownerFlash,ownerRemote,keys,ownerScope,{{6}},{{3}},4);
		// この試験では保管確認を代替し、復旧キーを外部へ出力しない。
		auto confirm=[](const VaultBinding& b,const Key& token){
			return b.generation==1 && b.vault==AnchorId{{3}} && vault_wrap_detail::nonzero(token);
		};
		REQUIRE(initial.enroll(password.data(),32,ManagerKdfMin,rng,guard,guard,confirm));
		REQUIRE(initial.use(1,password.data(),32,guard,[&](const Key& dek){
			const vault_directory::Format::Records fields{{{1,ownerScope.device.data(),16},{2},{3,expected.data(),32},{4}}};
			return vault.initialize(dek,guard)==S::Ok && vault.put(1,7,fields,H::Discard,dek,guard)==S::Ok;
		}));
		REQUIRE(ownerRemote.head.revision==3);
		initial.~Owner();
	}
	Owner& owner=*new(ownerSpace) Owner(ownerFlash,ownerRemote,keys,ownerScope,{{7}},{{3}},4);
	Approval approval{peer};
	Port port(access,vault);
	auto verify=[&](auto allowed,auto use){
		return owner.use(1,password.data(),32,allowed,use);
	};
	REQUIRE(port.open(peer,{{{3}},7,2},{5000,10000},now,live,load,approval,verify,rng));
	password.clear();
	Owner::Status status;
	REQUIRE(approval.used && ownerRemote.head.revision==5 && owner.status(status,guard));
	REQUIRE(status.generation==1 && status.attempts==4 && status.recovery==4);
	// Pairedの16バイト本文をTLSで届ける。HTTPの検査はホスト側の実lwIPで行う。
	const Byte request[16]={1,0,0,0,0,0,0,0,7};
	{
		ClientContext context;
		REQUIRE(mbedtls_ssl_write(&client.ssl,request,sizeof(request))==16);
	}
	Byte body[16]{};
	std::size_t n=0;
	REQUIRE(tls.read(body,sizeof(body),n)==Result::Ready && n==16 && !mbedtls_ct_memcmp(body,request,n));
	auto lease=[&](const Peer& p,Resource kind,std::uint64_t record){ return port.lease(p,kind,record,now(),live,load); };
	REQUIRE(gate.admit(peer.channel,1,ManagerOperation::ReadPassword,7,now(),live,load,lease));
	auto permitted=[&](){ return gate.permit(peer.channel,1,now(),live,load,lease); };
	SecretBuffer<256> out;
	REQUIRE(port.read(peer,ManagerOperation::ReadPassword,7,out.data(),out.size(),n,now,live,load,permitted));
	REQUIRE(n==32 && permitted());
	std::size_t sent=0;
	REQUIRE(tls.write(out.data(),n,sent)==Result::Ready && sent==n);
	out.clear();
	REQUIRE(permitted() && gate.finish(peer.channel,1));
	REQUIRE(!gate.admit(peer.channel,1,ManagerOperation::ReadPassword,7,now(),live,load,lease));
	{
		ClientContext context;
		Key received;
		REQUIRE(mbedtls_ssl_read(&client.ssl,received.data(),received.size())==32);
		REQUIRE(!mbedtls_ct_memcmp(received.data(),expected.data(),32));
	}
	port.close();
	owner.~Owner();
	vault.~Vault();
	report("owner_log",sizeof(Owner));
	report("owner_commits",ownerRemote.head.revision);
	report("vault_and_port",sizeof(Vault)+sizeof(Port));
	report("tls_server_context",sizeof(tls));
}
#endif
void exercise(){
	auto& input=*reinterpret_cast<Input*>(0x101a0000);
	utc=input.epoch;
	TLS_CHECK(mbedtls_platform_set_time(currentTime));
	Random rng(input.entropy[0]);
	Identity identity;
	DeviceKeys keys;
	startKeys(keys);
	{
		Key scalar;
		std::copy_n(input.server.scalar,32,scalar.data());
		mbedtls_platform_zeroize(input.server.scalar,32);
#ifndef KEYCORE_TEST_ANCHOR_TLS
		DeviceKeys::TlsImage sealed;
		const VaultDataBinding target{{{5}},1,1};
		REQUIRE(keys.protect(sealed,target,scalar,rng));
		scalar.clear();
		REQUIRE(keys.recover(scalar,target,sealed));
#endif
		identity.load(input.ca,input.server.certificate,scalar,rng);
	}
#ifdef KEYCORE_TEST_ANCHOR_TLS
	AnchorPeer pin;
	REQUIRE(input.server.certificate.size<=768);
	TLS_CHECK(mbedtls_sha256(input.server.certificate.data,input.server.certificate.size,pin.data(),0));
#endif
	ManagerClientFingerprint registered;
	REQUIRE(input.client.certificate.size<=768);
	TLS_CHECK(mbedtls_sha256(input.client.certificate.data,input.client.certificate.size,registered.data(),0));
	Link serverLink{toClient,toServer},clientLink{toServer,toClient};
	Client* client=nullptr;
	{
		ClientContext context;
#ifdef KEYCORE_TEST_ANCHOR_TLS
		client=new(clientSpace) Client(input,clientLink,&keys);
#else
		client=new(clientSpace) Client(input,clientLink,nullptr);
#endif
	}
	mbedtls_platform_zeroize(&input,sizeof input);
	ManagerTlsMbedTls tls;
	auto start=[&](bool trusted){
		return tls.startPaired(identity.cert,identity.key,identity.ca,trusted,mbedtls_ctr_drbg_random,&rng.ctx,&serverLink,Link::send,Link::recv);
	};
	REQUIRE(!start(false) && start(true));
	bool serverReady=false,clientReady=false;
	for(Word step=0;step<256 && (!serverReady || !clientReady);++step){
		if(!clientReady){ ClientContext context; clientReady=client->step(); }
		if(!serverReady){
			const auto rc=tls.handshake();
			REQUIRE(rc==Result::Ready || rc==Result::Pending);
			serverReady=rc==Result::Ready;
		}
	}
	REQUIRE(serverReady && clientReady);
	report("handshake",1);
#ifdef KEYCORE_TEST_ANCHOR_TLS
	{
		ClientContext context;
		checkPolicy(client->ssl,client->identity,pin);
		REQUIRE(!toServer.size && !toClient.size);
	}
	Lease lease;
	AnchorTls<Lease> transport(client->ssl,lease,scope,pin,client->identity.cert,client->identity.ca);
	Responder responder{tls,registered,rng};
	Pipe pipe{transport,responder};
	AnchorId session;
	{ ClientContext context; REQUIRE(client->rng(session.data(),session.size())); }
	transactions(pipe,keys,session);
	REQUIRE(!toServer.size && !toClient.size);
#else
	serve(tls,*client,registered,keys,rng);
	utc+=7200;
#endif
	ManagerClientFingerprint fingerprint;
	REQUIRE(!tls.clientFingerprint(fingerprint));
	Byte expired[16]{};
	std::size_t count=0;
	REQUIRE(tls.read(expired,sizeof(expired),count)==Result::Failed && !count && !tls.established());
	tls.close();
	{ ClientContext context; client->~Client(); }
	keys.stop();
}
}

extern "C" volatile Word stack_bottom[4096];
extern "C" void test(){
	exercise();
	Word freeWords=0;
	while(freeWords<4096 && stack_bottom[freeWords]==0xaabbccdd){ ++freeWords; }
	const Word stack=(4096-freeWords)*sizeof(Word);
	report("shared_stack_written",stack);
	report("server_pool_peak",serverPool.peak*Pool::Unit);
	report("server_pool_extent",serverPool.extent*Pool::Unit);
	report("client_pool_peak",clientPool.peak*Pool::Unit);
	report("server_allocation_calls",serverPool.allocations);
	REQUIRE(freeWords>=256 && !serverPool.live && !clientPool.live);
	REQUIRE(vault_directory::zero(serverPool.heap,sizeof(serverPool.heap)));
	REQUIRE(vault_directory::zero(clientPool.heap,sizeof(clientPool.heap)));
	finish(0);
}
