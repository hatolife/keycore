#include "../keycore/platform/rp2350/device_keys.hpp"
#ifdef KEYCORE_ARM_LINK_PROBE
#include "arm_verifier_stubs.hpp"
using namespace keycore;
using namespace keycore::rp2350;
struct PageCallbacks {
	bool (*inspect)(RootPage&);
	bool (*readPair)(unsigned,std::uint8_t*);
	bool (*denyUntilReset)();
};
extern "C" bool keycore_start_keys(DeviceKeys& keys,const DeviceBoot& boot,DeviceEnrollment e,PageCallbacks& p){
	return keys.start(boot,e,p);
}
extern "C" bool keycore_use_keys(DeviceKeys& keys,const VaultBinding& owner,const VaultDataBinding& b,
		const SecretBuffer<32>& factor,SecretBuffer<32>& key,bool (*rng)(std::uint8_t*,std::size_t)){
	WrappedVaultKey wrap;
	DeviceKeys::TlsImage tls;
	DeviceKeys::VerifierImage verifier;
	return keys.wrap(wrap,owner,factor,key,rng) && keys.unwrap(key,wrap,owner,factor) &&
		keys.protect(tls,b,key,rng) && keys.recover(key,b,tls) &&
		keys.protect(verifier,b,key,rng) && keys.recover(key,b,verifier);
}
extern "C" bool keycore_key_mac(DeviceKeys& keys,const AnchorScope& scope,const std::uint8_t* p,std::size_t n,std::uint8_t* out){
	return DeviceKeys::LogAuth(keys,scope).mac(p,n,out);
}
#else
#include "device_fixture.hpp"
#include "../keycore/auth/secret/manager_credential.hpp"
#include <random>

#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "boot_medium.hpp"
namespace {
using namespace device_fixture;
bool cleared(const Key& k){ return !vault_data_detail::nonzero(k.data(),k.size()); }
bool equal(const Key& a,const Key& b){ return !mbedtls_ct_memcmp(a.data(),b.data(),a.size()); }
// 別個体でも真正な起動記録を用意する。個体が異なれば保護ページを読み始めない。
void journal(const Fixture& f){
	std::random_device random;
	boot_test::TestKey key;
	for(auto& b:key){ b=static_cast<Byte>(random()); }
	for(unsigned trial=0;trial<3;++trial){
		boot_test::Rig rig(key);
		auto device=f.enrollment.device;
		if(trial==2){ device[3]^=1; }
		rig.policy.scope.device=device;
		rig.auth.scope=rig.channel.scope=rig.policy.scope;
		rig.monitor.policy=rig.policy;
		if(!trial){ rig.start(); }
		else{
			boot_test::advance(rig);
			CHECK(rig.channel.head.revision==5);
		}
		rig.monitor.operation=BootCheck::Authorize;
		boot_test::Journal log(rig.flash,rig.auth,rig.channel,rig.monitor,rig.policy,boot_test::session());
		DeviceBoot b;
		CHECK(log.authorize(b) && b.ready() && b.device==device);
		Page p;
		std::copy_n(f.page.raw.data(),32,p.raw.data());
		DeviceKeys d;
		CHECK(d.start(b,f.enrollment,p)==(trial!=2));
		CHECK(p.calls==(trial==2?0u:11u) && p.closed==(trial!=2));
	}
	mbedtls_platform_zeroize(key.data(),key.size());
}
void admission(const Fixture& f){
	for(unsigned change=0;change<15;++change){
		DeviceKeys d;
		Page p;
		auto b=boot(f.enrollment.device);
		auto e=f.enrollment;
		switch(change){
		case 0: b.isolation=Isolation::Result::Boot; break;
		case 1: b.floor.minimum=24; break;
		case 2: b.record.phase=BootPhase::Trying; break;
		case 3: b.record.phase=BootPhase::Confirming; break;
		case 4: b.verified[1].hash[12]^=128; break;
		case 5: b.running.slot=0; break;
		case 6: b.record.current.version=0; break;
		case 7: b.record.next=b.running; break;
		case 8: e.device={}; break;
		case 9: e.key={}; break;
		case 10: e.key=e.device; break;
		case 11: e.generation=0; break;
		case 12: e.confirmation={}; break;
		case 13: b.device={}; break;
		case 14: b.device[4]^=1; break;
		}
		CHECK(!d.start(b,e,p) && !p.calls && !d.start(boot(f.enrollment.device),f.enrollment,p) && !p.calls);
	}
	for(unsigned change=0;change<18;++change){
		DeviceKeys d;
		auto e=f.enrollment;
		Page p;
		std::copy_n(f.page.raw.data(),32,p.raw.data());
		switch(change){
		case 0: p.view.page=62; break;
		case 1: p.view.lock0=1; break;
		case 2: p.view.lock1^=0x200; break;
		case 3: p.view.software=0; break;
		case 4: p.view.page62Lock0=0x10101; break;
		case 5: p.view.page63Lock0=0x404040; break;
		case 6: p.view.verified=false; break;
		case 7: e.key[0]^=1; break;
		case 8: e.generation++; break;
		case 9: e.device[0]^=1; break;
		case 10: e.confirmation[31]^=1; break;
		case 11: p.raw.clear(); break;
		case 12: std::fill_n(p.raw.data(),32,255); break;
		case 13: p.raw.data()[31]^=1; break;
		case 14: p.onCall=[&](unsigned n){ if(n==10){ p.view.software=13; } }; break;
		case 15: p.onCall=[&](unsigned n){ if(n==10){ p.view.page=61; } }; break;
		case 16: p.onCall=[&](unsigned n){ if(n==5){ d.stop(); } }; break;
		case 17: p.view.lock1=0x3c3c3c; break;
		}
		CHECK(!d.start(boot(e.device),e,p) && p.closed);
		if(change<7 || change==17){ CHECK(p.calls==3); }
		Key k; k.data()[2]=42;
		CHECK(!d.recover(k,f.target(),f.tls) && cleared(k));
	}
	for(unsigned n=1;n<=11;++n){
		for(bool reenter:{false,true}){
			DeviceKeys d;
			Page p;
			std::copy_n(f.page.raw.data(),32,p.raw.data());
			if(reenter){
				p.onCall=[&](unsigned at){ if(n==at){ CHECK(!d.start(boot(f.enrollment.device),f.enrollment,p)); } };
			}else{ p.failAt=n; }
			CHECK(!d.start(boot(f.enrollment.device),f.enrollment,p) && p.closed && p.calls<=11);
			CHECK(!d.start(boot(f.enrollment.device),f.enrollment,p));
		}
	}
}
void bindings(Fixture& f,DeviceKeys& d){
	auto nonce=[&](Byte* p,std::size_t n){ CHECK(n==12); std::copy_n(f.nonce.data(),n,p); return true; };
	WrappedVaultKey wrap;
	Key out;
	CHECK(d.wrap(wrap,f.binding(),f.factor,f.dek,nonce));
	CHECK(std::equal(wrap.ciphertext.begin(),wrap.ciphertext.end(),f.wrap.begin()) &&
		std::equal(wrap.tag.begin(),wrap.tag.end(),f.wrap.begin()+32));
	CHECK(d.unwrap(out,wrap,f.binding(),f.factor) && equal(out,f.dek));
	CHECK(!d.unwrap(out,wrap,f.binding(),f.other) && cleared(out));
	CHECK(!d.wrap(wrap,f.binding(),f.dek,f.dek,nonce));
	CHECK(!d.wrap(wrap,f.binding(),out,f.dek,nonce));
	auto b=f.binding(); ++b.generation;
	CHECK(!d.unwrap(out,wrap,b,f.factor));
	b=f.binding(); b.purpose=VaultUnlock::Recovery;
	CHECK(!d.wrap(wrap,b,f.factor,f.dek,nonce) && !d.unwrap(out,wrap,b,f.factor));
	auto fail=[](Byte*,std::size_t){ return false; };
	CHECK(!d.wrap(wrap,f.binding(),f.factor,f.dek,fail) && d.unwrap(out,wrap,f.binding(),f.factor));
	DeviceKeys::TlsImage tls;
	DeviceKeys::VerifierImage verifier;
	CHECK(d.protect(tls,f.target(),f.dek,nonce) && tls.record.bytes==f.tls.record.bytes);
	CHECK(d.protect(verifier,f.target(),f.dek,nonce) && verifier.record.bytes==f.verifier.record.bytes);
	CHECK(d.recover(out,f.target(),tls) && equal(out,f.dek));
	CHECK(!d.recover(out,f.target(),DeviceKeys::TlsImage{verifier.record}) && cleared(out));
	CHECK(!d.recover(out,f.target(),DeviceKeys::VerifierImage{tls.record}) && cleared(out));
	auto changed=f.target(); ++changed.record;
	CHECK(!d.recover(out,changed,tls));
	CHECK(!d.protect(tls,f.target(),f.dek,fail) && tls.record.bytes==f.tls.record.bytes);
	for(std::size_t i=0;i<tls.record.bytes.size();++i){
		auto bad=tls; bad.record.bytes[i]^=1;
		out.data()[5]=12;
		CHECK(!d.recover(out,f.target(),bad) && cleared(out));
	}
	const Byte message[]="example";
	for(unsigned i=0;i<8;++i){
		auto s=f.scope();
		switch(i){
		case 1: s.purpose=AnchorPurpose::Owner; break;
		case 2: s.object++; break;
		case 3: ++s.generation; break;
		case 4: s.key[0]^=1; break;
		case 5: s.device[0]^=1; break;
		case 6: s.purpose={}; break;
		case 7: s.purpose=AnchorPurpose::Firmware; break;
		}
		Tag tag=f.tag;
		CHECK(DeviceKeys::LogAuth(d,s).mac(message,sizeof(message)-1,tag.data())==(i<3));
		CHECK((tag==Tag{})==(i>=3) && (tag==f.tag)==(i==0));
	}
	DeviceKeys second;
	Page p;
	std::copy_n(f.other.data(),32,p.raw.data());
	auto e=f.enrollment; e.confirmation=f.otherConfirmation;
	CHECK(second.start(boot(f.enrollment.device),e,p));
	CHECK(!second.recover(out,f.target(),tls) && !second.unwrap(out,wrap,f.binding(),f.factor));
	CHECK(!second.start(boot(f.enrollment.device),e,p));
	CHECK(!second.recover(out,f.target(),verifier));
}
void credentials(const Fixture& f,DeviceKeys& d){
	std::random_device random;
	auto rng=[&](Byte* p,std::size_t n){ while(n--){ *p++=static_cast<Byte>(random()); } return true; };
	Key password,factor,owner,actual,stored,recovery,external;
	CHECK(rng(password.data(),password.size()) && rng(recovery.data(),recovery.size()));
	ManagerCredential c;
	auto binding=f.binding();
	CHECK(createManagerCredential(c,7,ManagerKdfMin,password.data(),password.size(),rng,&factor));
	WrappedVaultKey first,backup;
	CHECK(d.wrap(first,binding,factor,f.dek,rng));
	VaultMbedTlsAead aead;
	auto rescue=binding; rescue.purpose=VaultUnlock::Recovery;
	CHECK(deriveRecoveryWrappingKey(recovery,external) && wrapVaultKey(backup,rescue,external,f.dek,aead,rng));
	DeviceKeys::VerifierImage image;
	std::copy_n(c.verifier.data(),32,stored.data());
	CHECK(d.protect(image,f.target(),stored,rng));
	c.verifier.fill(0); stored.clear(); factor.clear();
	CHECK(d.recover(stored,f.target(),image));
	std::copy_n(stored.data(),32,c.verifier.data()); stored.clear();
	CHECK(verifyManagerCredential(c,7,password.data(),32,&owner)==ManagerVerifyResult::Match);
	CHECK(d.unwrap(actual,first,binding,owner) && equal(actual,f.dek));
	password.data()[0]^=1;
	CHECK(verifyManagerCredential(c,7,password.data(),32,&owner)==ManagerVerifyResult::Mismatch && cleared(owner));
	++binding.generation;
	CHECK(createManagerCredential(c,8,ManagerKdfMin,password.data(),32,rng,&factor));
	WrappedVaultKey next;
	CHECK(d.wrap(next,binding,factor,actual,rng));
	CHECK(!d.unwrap(actual,first,binding,factor) && cleared(actual));
	CHECK(d.unwrap(actual,next,binding,factor) && equal(actual,f.dek));
	auto reentrant=[&](Byte* p,std::size_t n){
		Key temp;
		CHECK(!d.recover(temp,f.target(),f.tls));
		return rng(p,n);
	};
	const auto tag=next.tag;
	CHECK(!d.wrap(next,binding,factor,actual,reentrant) && next.tag==tag);
	CHECK(!d.unwrap(actual,next,binding,factor) && cleared(actual));
	CHECK(unwrapVaultKey(actual,backup,rescue,external,aead) && equal(actual,f.dek));
}
}
int main(){
	Fixture f;
	journal(f); admission(f);
	DeviceKeys d;
	CHECK(d.start(boot(f.enrollment.device),f.enrollment,f.page) && f.page.closed && f.page.calls==11);
	bindings(f,d);
	credentials(f,d);
	std::cout<<"Bound boot journal, device keys, page interruptions, independent vectors, PIN change and recovery PASS\n";
}
#endif
