#pragma once
#include "../arm_vault/fixture.hpp"
#include "cases.hpp"
#include "../../keycore/platform/rp2350/vault_owner_log.hpp"
#include "../../keycore/platform/rp2350/vault_https.hpp"
#include "../arm_vault_tls/identity.hpp"

#ifdef KEYCORE_VAULT_RELAY_ANCHORS
#include "two_anchors.hpp"
#else
namespace {
constexpr Word Trials=Last;
using Backing=Remote;
}
#endif

namespace {
using Fingerprint=ManagerClientFingerprint;
using Registry=ManagerClientRegistry<2>;
using Resource=ManagerClientResource;
using Peer=ManagerClientPeer;
using Scope=ManagerClientScope;
using Anchor=IndependentAnchor<Backing>;
using Vault=LargeVault<Flash,Anchor,Random>;
__attribute__((section(".owner_flash"))) Byte ownerMemory[2*Sector];
using OwnerFlash=TestFlash<2,ownerMemory>;
using Owner=VaultOwnerLog<OwnerFlash,Backing>;
// 取得クライアントの秘密鍵はホストだけに置く。
struct Material {
	Word epoch;
	Byte entropy[64];
	Der ca;
	Pair server;
	Fingerprint registered;
	char csrf[Trials][32];
	Byte secret[256];
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
	Locations locations;
#endif
};
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
static_assert(sizeof(Material)==6080,"three connections");
#else
static_assert(sizeof(Material)==2828,"fixture layout");
#endif
bool permitted(){ return true; }
// 認証試行の回数は接続をまたいで検査する。
struct Device {
	DeviceKeys keys;
	Random rng;
	Identity identity;
	ManagerAccess access{{true,true,true}};
	Registry::Image image{};
	Flash data;
	OwnerFlash users;
	const AnchorScope body{{{1}},{{2}},1,1,AnchorPurpose::Vault};
	const AnchorScope control{{{1}},{{2}},1,2,AnchorPurpose::Owner};
	Backing remote,user;
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
	const bool lose,delay;
	Word first() const{ return lose?Word(Basic):Trials; }
	bool live() const{ return user.live() && remote.live(); }
#else
	Word first() const{ return Basic; }
	bool live() const{ return true; }
#endif
	AnchorId nonce(){
		AnchorId result;
		REQUIRE(rng(result.data(),result.size()) && result!=AnchorId{});
		return result;
	}
	Anchor anchor{remote,body,nonce()};
	Vault vault{data,anchor,rng,keys,{{3}},body};
	Owner owner{users,user,keys,control,nonce(),{{3}},4};
	Fingerprint registered{};
	Key password;
	char csrf[Trials][33]{};
	explicit Device(Material& m):rng(m.entropy),
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
		remote(body,m.locations.files),user(control,m.locations.owner),lose(m.locations.scenario==1),delay(m.locations.scenario==2),
#endif
		registered(m.registered){
		startKeys(keys);
		Key scalar;
		std::copy_n(m.server.scalar,32,scalar.data());
		mbedtls_platform_zeroize(m.server.scalar,sizeof m.server.scalar);
		DeviceKeys::TlsImage sealed;
		const VaultDataBinding binding{{{5}},1,1};
		REQUIRE(keys.protect(sealed,binding,scalar,rng));
		scalar.clear();
		REQUIRE(keys.recover(scalar,binding,sealed));
		identity.load(m.ca,m.server.certificate,scalar,rng);
		scalar.clear();
		for(unsigned i=0;i<Trials;++i){ std::copy_n(m.csrf[i],32,csrf[i]); }
		REQUIRE(access.select(ManagerMode::Paired,true));
		REQUIRE(Registry::add(Registry::initial(),registered,Resource::Password,7,image));
	}
	[[gnu::noinline]] void seed(Material& m){
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
		REQUIRE(m.locations.scenario<=2 && m.locations.files.pin!=m.locations.owner.pin);
		remote.open(m.locations.files,rng,keys);
		user.open(m.locations.owner,rng,keys);
#endif
		REQUIRE(rng(password.data(),32));
		auto confirm=[](const VaultBinding& b,const Key& token){
			return b.generation==1 && b.vault==AnchorId{{3}} && vault_wrap_detail::nonzero(token);
		};
		REQUIRE(owner.enroll(password.data(),32,ManagerKdfMin,rng,permitted,permitted,confirm));
		REQUIRE(owner.use(1,password.data(),32,permitted,[&](const Key& dek){
			const vault_directory::Format::Records fields{{{1,body.device.data(),16},{2},{3,m.secret,sizeof m.secret},{4}}};
			return vault.initialize(dek,permitted)==S::Ok && vault.put(1,7,fields,H::Discard,dek,permitted)==S::Ok;
		}));
		REQUIRE(user.head.revision==3 && remote.head.revision==2);
		mbedtls_platform_zeroize(&m,sizeof m);
	}
	~Device(){ keys.stop(); mbedtls_platform_zeroize(csrf,sizeof csrf); }
};
struct Monitor {
	const Word trial;
	Word channel,generation=8,tick=100;
	bool held=false,live=true;
	void* parameter=nullptr;
	void (*during)(void*)=nullptr;
	explicit Monitor(Word n):trial(n),channel(0x12000000u+n){}
	bool claim(TlsConnection& c){
		if(held || !live){ return false; }
		held=true; c={channel,generation,tick}; return true;
	}
	TlsObservation observe() const{
		if(during){ during(parameter); }
		return {channel,generation,tick,live,trial!=NoTime};
	}
	void release(const TlsConnection& c){
		REQUIRE(held && channel==c.channel);
		held=live=false;
	}
};
struct TrialPolicy {
	Device& d;
	Monitor& m;
	bool used=false,authorized=false,revoke=false,badOwner=false;
	unsigned checks=0;
	Word now() const{ return m.tick; }
	VaultDataBinding target(const Peer&) const{ return {{{3}},7,2}; }
	ManagerHttpPolicy http(const Peer&) const{
		REQUIRE(m.trial && m.trial<=Trials);
		return {"keycore.test","https://keycore.test",d.csrf[m.trial-1],16};
	}
	bool load(Registry::Image& image){
		++checks;
		if(revoke){ return Registry::revoke(d.image,1,image); }
		image=d.image; return true;
	}
	bool current(const Peer& p,const VaultDataBinding& b) const{
		return m.live && d.live() && p.fingerprint==d.registered && p.channel==m.channel && p.generation==d.access.generation() &&
			b.vault==AnchorId{{3}} && b.generation==2 && b.record==7;
	}
	bool valid(const Peer& p,const Scope& s,const VaultDataBinding& b) const{
		return current(p,b) && m.trial!=NoConsent && s.client==1 && s.registration==1 &&
			s.resource==Resource::Password && s.record==b.record;
	}
	bool consume(const Peer& p,const Scope& s,const VaultDataBinding& b){
		if(used || !valid(p,s,b)){ return false; }
		used=true; return true;
	}
	template<class Guard,class Use> bool authorize(const Peer& p,const VaultDataBinding& b,Guard guard,Use use){
		REQUIRE(!authorized && current(p,b) && !used);
		authorized=true;
		// 本人入力を試験用の一時秘密で代替する。通常側からの入力をパスワードに変換しない。
		Key input;
		std::copy_n(d.password.data(),32,input.data());
		if(m.trial==BadPassword){ input.data()[0]^=1; }
		return d.owner.use(1,input.data(),32,guard,use);
	}
	bool ownerCurrent(){
		Owner::Status status;
		return !badOwner && d.owner.status(status,permitted) && status.generation==1 && status.attempts==4;
	}
	void close(){
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
		d.user.timing(nullptr,0); d.remote.timing(nullptr,0);
#endif
		if(m.trial && m.trial<=Trials){ mbedtls_platform_zeroize(d.csrf[m.trial-1],33); }
	}
};
using Application=VaultHttps<2,Vault,TrialPolicy,Random>;
struct Handler:Application {
	TrialPolicy& policy;
	Handler(Device& d,TrialPolicy& p):Application(d.access,d.vault,p,d.rng),policy(p){}
	template<class Guard> bool begin(ManagerTlsMbedTls& tls,const TlsConnection& c,Guard valid){
		if(!Application::begin(tls,c,valid)){ return false; }
		auto& m=policy.m;
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
		if(m.trial==Busy || (m.trial==Trials && policy.d.delay)){
			// 同じ42往復でHTTPの5秒期限の内外を検査する。実測の遅延ではない。
			const Word cost=m.trial==Busy?100:120;
			policy.d.user.timing(&m.tick,cost);
			policy.d.remote.timing(&m.tick,cost);
		}
#endif
		if(m.trial==Revoke){ policy.revoke=true; }
		if(m.trial==Deadline){ m.tick+=5000; }
		if(m.trial==Disconnect){ ++m.generation; }
		return true;
	}
	template<class Guard> ManagerTlsResult process(ManagerTlsMbedTls& tls,const TlsRelayBio& io,Guard guard){
		const auto result=Application::process(tls,io,guard);
		if(result==ManagerTlsResult::Ready){
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
			if(policy.m.trial==Trials && !policy.d.delay){ policy.d.remote.revoke(); }
#endif
			if(policy.m.trial==LateRevoke){ policy.revoke=true; }
			if(policy.m.trial==LateCancel){ policy.m.live=false; }
			if(policy.m.trial==StaleOwner){ policy.badOwner=true; }
		}
		return result;
	}
};
using Relay=TlsRelay<Monitor,Handler>;
struct Session {
	Device& d;
	Monitor monitor;
	TrialPolicy policy;
	Handler app;
	Relay relay;
	Word initial;
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
	const Word ownerReads=d.user.reads,bodyReads=d.remote.reads;
#endif
	bool complete=false;
	Session(Device& device,Word n):d(device),monitor(n),policy{d,monitor},app(d,policy),relay(monitor,app),
		initial(d.user.head.revision){}
	bool start(){
		return relay.open(d.identity.cert,d.identity.key,d.identity.ca,mbedtls_ctr_drbg_random,&d.rng.ctx);
	}
	[[gnu::noinline]] void duplicateOpen(){
		// 同じ保管庫の利用中は監視元が2本目をアプリ処理の前に拒否する。
		Relay duplicate(monitor,app);
		REQUIRE(!duplicate.open(d.identity.cert,d.identity.key,d.identity.ca,mbedtls_ctr_drbg_random,&d.rng.ctx));
		REQUIRE(duplicate.closed() && relay.poll());
	}
	TlsProgress next(const TlsFrame& in,TlsFrame& out){
		++monitor.tick;
		if(monitor.trial==Busy && monitor.tick==101){
			duplicateOpen();
		}
		if(monitor.trial==Watchdog){ monitor.tick+=30000; REQUIRE(!relay.poll() && relay.closed()); }
		if(monitor.trial==Cancel){ relay.cancel(); }
		const auto rc=relay.step(in,out);
		if(rc==TlsProgress::Denied){ REQUIRE(out==TlsFrame{}); }
		if(rc==TlsProgress::Complete){ REQUIRE(!complete); complete=true; }
		return rc;
	}
	void verify(){
		const auto n=monitor.trial;
#ifdef KEYCORE_VAULT_RELAY_ANCHORS
		if(n==Basic || n==Busy || n==Fragmented || n==Last || (n==Trials && d.delay)){
			REQUIRE(d.user.head.revision==initial+2 && d.remote.head.revision==2);
			REQUIRE(d.user.reads-ownerReads==24 && d.remote.reads-bodyReads==14);
			REQUIRE(d.user.writes==initial+2 && d.remote.writes==2);
			if(n==Busy){ REQUIRE(monitor.tick>=4300 && monitor.tick<5100); }
		}
		if(n==Trials){
			REQUIRE(!complete && relay.closed() && !monitor.held && policy.authorized && d.live()==d.delay);
			REQUIRE(policy.used==!d.lose && d.remote.head.revision==2);
			if(d.lose){
				REQUIRE(!d.user.live() && d.remote.live() && d.owner.uncertain() && d.user.head.revision==18);
			}else{
				REQUIRE(d.user.live() && d.remote.live()==d.delay && !d.owner.uncertain() && d.user.head.revision==5);
				REQUIRE(!d.delay || monitor.tick>=5140);
			}
			return;
		}
#endif
		const bool success=n==Basic || n==Busy || n==Fragmented || n==Last;
		const bool consumed=success || n==StaleOwner || n==LateRevoke || n==LateCancel;
		REQUIRE(complete==success && relay.closed() && !monitor.held);
		REQUIRE(policy.used==consumed && policy.authorized==(consumed || n==BadPassword));
		REQUIRE(d.user.head.revision==initial+(consumed?2:n==BadPassword?1:0));
		REQUIRE(d.remote.head.revision==2);
		Owner::Status current;
		REQUIRE(d.owner.status(current,permitted) && current.recovery==4);
		REQUIRE(current.attempts==(n==BadPassword?3:4));
	}
};
}
