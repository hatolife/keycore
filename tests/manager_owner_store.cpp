#include "manager_owner_store.hpp"
#include "manager_http_credential_provider.hpp"
#include "manager_http_vault_unlock.hpp"
#include "manager_vault_mbedtls.hpp"
#include <keycore/manager_http_owner_auth.hpp>
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <mbedtls/md.h>
#else
#include <openssl/hmac.h>
#endif
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Auth {
	std::array<unsigned char,32> key{};
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0; }
#else
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ unsigned len=0; return HMAC(EVP_sha256(),key.data(),static_cast<int>(key.size()),p,n,out,&len) && len==32; }
#endif
};
struct Flash {
	std::array<std::uint8_t,8192> bytes;
	std::size_t budget=bytes.size();
	Flash(){ bytes.fill(0xff); }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ if(off+n>bytes.size() || n!=256 || off%256){ return false; } std::copy_n(bytes.data()+off,n,out); return true; }
	bool program(std::size_t off,const std::uint8_t* p,std::size_t n){
		if(off+n>bytes.size() || n!=256 || off%256){ return false; }
		for(std::size_t i=0;i<n;++i){ if(!budget || (bytes[off+i]&p[i])!=p[i]){ return false; } --budget; bytes[off+i]&=p[i]; } return true;
	}
};
using Log=ManagerOwnerLog<252,256,16,Flash,Auth>;
using C=EnrollmentCommit; using S=EnrollmentStoreState;
// 保存層だけの検証用構造。暗号文の復号可能性はここでは検証しない。
RecoverySnapshot record(std::uint32_t generation){
	RecoverySnapshot r; r.binding.generation=generation; r.binding.vault.fill(3);
	r.owner.credential.generation=generation; r.owner.credential.version=1; r.owner.credential.iterations=ManagerKdfMin; r.owner.credential.salt.fill(4); r.owner.credential.verifier.fill(5);
	r.owner.attempts={generation,1,8}; r.owner.recoveryAttempts={generation,1,8};
	VaultKeySlots slots; slots.owner.version=slots.recovery.version=1; slots.owner.binding=r.binding; slots.recovery.binding=vault_recovery_detail::recoveryBinding(r.binding);
	slots.owner.nonce.fill(6); slots.recovery.nonce.fill(7); CHECK(encodeVaultSlots(r.owner.keys,slots,r.binding)); return r;
}
void testStore(){
	Flash flash; Auth auth; auth.key.fill(0x42); Log log(flash,auth);
	bool permitted=true, virgin=false; auto permit=[&](){ return permitted; }; auto factory=[&](){ return virgin; }; auto yes=[](){ return true; };
	using Store=ManagerOwnerStore<Log,decltype(permit),decltype(factory)>;
	Store store(log,permit,factory,8); const auto initial=record(1);
	CHECK(store.initialState()==S::Unavailable && store.commitInitial(initial.owner,yes)==C::Conflict);
	virgin=true; CHECK(store.initialState()==S::Virgin); permitted=false;
	CHECK(store.commitInitial(initial.owner,yes)==C::Denied && store.initialState()==S::Virgin);
	permitted=true; CHECK(store.commitInitial(initial.owner,yes)==C::Saved && store.initialState()==S::Occupied);
	virgin=false; CHECK(store.commitInitial(initial.owner,yes)==C::Conflict);
	ManagerAttemptRecord a; CHECK(store.load(a) && a==initial.owner.attempts);
	auto invalid=a; invalid.remaining=0; ++invalid.revision; CHECK(!store.replace(a,invalid));
	ManagerAttemptBudget<Store> budget(store,8); CHECK(budget.attempt(yes,[](std::uint32_t){ return ManagerVerifyResult::Mismatch; })==ManagerAttemptResult::Rejected);
	CHECK(store.load(a) && a.remaining==7 && a.revision==2);
	CHECK(budget.attempt(yes,[](std::uint32_t){ return ManagerVerifyResult::Match; })==ManagerAttemptResult::Accepted);
	CHECK(store.load(a) && a.remaining==8 && a.revision==4);
	RecoverySnapshot before; CHECK(store.loadRecovery(before)); CHECK(before.owner.recoveryAttempts==initial.owner.recoveryAttempts);
	auto reserved=before; --reserved.owner.recoveryAttempts.remaining; ++reserved.owner.recoveryAttempts.revision;
	auto tampered=reserved; tampered.owner.credential.verifier[0]^=1; CHECK(store.reserveRecovery(before,tampered,yes)==C::Failed);
	CHECK(store.reserveRecovery(before,reserved,yes)==C::Saved && store.reserveRecovery(before,reserved,yes)==C::Conflict);
	auto next=record(2); next.binding.vault[0]^=1; CHECK(store.commitRecovery(reserved,next,yes)==C::Failed);
	next=record(2); CHECK(store.commitRecovery(reserved,next,yes)==C::Saved && store.commitRecovery(reserved,next,yes)==C::Conflict);
	Log reboot(flash,auth); Store reopened(reboot,permit,factory,8); RecoverySnapshot loaded; CHECK(reopened.loadRecovery(loaded) && loaded.binding.generation==2 && loaded.owner.attempts==next.owner.attempts);
	auto third=record(3); auto stale=loaded; --stale.owner.attempts.remaining;
	CHECK(reopened.commitChange(stale,third,yes)==C::Failed);
	auto invalidNext=third; invalidNext.owner.recoveryAttempts.remaining=7;
	CHECK(reopened.commitChange(loaded,invalidNext,yes)==C::Failed);
	CHECK(reopened.commitChange(loaded,third,[](){ return false; })==C::Denied);
	CHECK(reopened.commitChange(loaded,third,yes)==C::Saved && reopened.commitChange(loaded,third,yes)==C::Conflict);
	CHECK(reopened.loadRecovery(loaded) && loaded.binding.generation==3);
	flash.budget=260; auto nextAttempt=loaded.owner.attempts; --nextAttempt.remaining; ++nextAttempt.revision;
	CHECK(!reopened.replace(loaded.owner.attempts,nextAttempt) && reopened.initialState()==S::Unavailable);
	Log reboot2(flash,auth); Store damaged(reboot2,permit,factory,8); CHECK(!damaged.loadRecovery(loaded) && damaged.initialState()==S::Unavailable);
}
void testHttpCredential(){
	Flash flash; Auth auth; auth.key.fill(0x42); Log log(flash,auth);
	bool permitted=true; auto permit=[&](){ return permitted; }; auto factory=[](){ return true; };
	using Store=ManagerOwnerStore<Log,decltype(permit),decltype(factory)>;
	Store store(log,permit,factory,8); auto initial=record(1);
	const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase"); constexpr std::size_t length=15;
	SecretBuffer<32> wrapping,dek,recovery; VaultMbedTlsAead aead; VaultKeySlots slots; unsigned serial=0;
	auto rng=[&](std::uint8_t* p,std::size_t n){ ++serial; for(std::size_t i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(i+serial); } return true; };
	CHECK(createManagerCredential(initial.owner.credential,1,ManagerKdfMin,password,length,rng,&wrapping));
	CHECK(prepareInitialVault(slots,recovery,initial.binding,wrapping,aead,rng) && encodeVaultSlots(initial.owner.keys,slots,initial.binding));
	CHECK(unwrapVaultKey(dek,slots.owner,initial.binding,wrapping,aead)); wrapping.clear(); recovery.clear();
	CHECK(store.commitInitial(initial.owner,[](){ return true; })==C::Saved);
	ManagerAccess access({true,true,false}); CHECK(access.select(ManagerMode::Secure,true));
	ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle secrets(access,owner);
	struct Port {
		std::uint32_t now=10; bool live=true,allowed=true;
		std::uint32_t clock() const{ return now; }
		bool connected(const ManagerHttpPeer&) const{ return live; }
		bool authenticationPermitted(const ManagerHttpPeer&) const{ return allowed; }
	} port;
	ManagerHttpCredentialProvider<Store,Port> provider(owner,coordinator,secrets,store,port,8);
	ManagerHttpOwnerAuth<decltype(provider)> service(access,owner,provider); ManagerHttpVaultUnlock<decltype(provider),VaultMbedTlsAead> vault(access,owner,secrets,provider,aead); const ManagerHttpRoute routes[]={service.route(),vault.route()}; ManagerHttpRouter<2> router(access,routes);
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true,0}; std::uint8_t out[32]{}; std::size_t written=0;
	using Status=ManagerHttpStatus;
	auto request=[&](const char* path,const char* body,std::size_t size){ ++peer.connection; return router.dispatch({true,{path,std::strlen(path)},{body,size}},peer,port.now,out,sizeof(out),written); };
	auto deliver=[&](bool delivered=true){ return router.responseComplete(peer.connection,delivered,port.now); };
	auto begin=[&](){ CHECK(request("/api/v1/owner-login-begin",nullptr,0)==Status::Ok && written==4); const auto id=manager_owner_format_detail::get32(out); CHECK(id && deliver()); return id; };
	auto verify=[&](std::uint32_t id,const std::uint8_t* pass,std::size_t n){ std::uint8_t body[132]{}; manager_owner_format_detail::put32(body,id); std::copy_n(pass,n,body+4); return request("/api/v1/owner-authenticate",reinterpret_cast<const char*>(body),n+4); };
	auto id=begin(); const auto fid=coordinator.beginFido(); CHECK(fid && verify(id,password,length-1)==Status::Busy); deliver(); CHECK(coordinator.finishFido(fid));
	CHECK(verify(id,password,length-1)==Status::Denied); deliver();
	ManagerAttemptRecord attempts; CHECK(store.load(attempts) && attempts.remaining==7);
	id=begin(); CHECK(verify(id,password,length)==Status::Ok && deliver()); CHECK(owner.authenticated(peer.channel,port.now) && !secrets.managerLease(peer.channel,port.now));
	CHECK(store.load(attempts) && attempts.remaining==8 && attempts.revision==4);
	auto unlock=[&](std::size_t n){ return request("/api/v1/vault-unlock",reinterpret_cast<const char*>(password),n); };
	CHECK(unlock(length-1)==Status::Denied); deliver(); CHECK(!secrets.managerLease(peer.channel,port.now) && store.load(attempts) && attempts.remaining==7);
	const auto fido=coordinator.beginFido(); CHECK(fido && unlock(length)==Status::Denied); deliver(); CHECK(coordinator.finishFido(fido) && !coordinator.writeActive());
	CHECK(unlock(length)==Status::Ok && !written && deliver()); const auto lease=secrets.managerLease(peer.channel,port.now); CHECK(lease);
	CHECK(secrets.withManagerKey(peer.channel,[&](){ return port.now; },[](){ return true; },[&](const SecretBuffer<32>& key){ return std::equal(key.data(),key.data()+32,dek.data()); }));
	CHECK(request("/api/v1/vault-lock",nullptr,0)==Status::Ok && deliver() && !secrets.managerLease(peer.channel,port.now) && owner.authenticated(peer.channel,port.now));
	CHECK(unlock(length)==Status::Ok && !deliver(false) && !secrets.managerLease(peer.channel,port.now) && !owner.authenticated(peer.channel,port.now));
	id=begin(); CHECK(verify(id,password,length)==Status::Ok && deliver());
	CHECK(store.load(attempts) && attempts.remaining==8 && attempts.revision==11);
	CHECK(request("/api/v1/owner-logout",nullptr,0)==Status::Ok && deliver() && !owner.authenticated(peer.channel,port.now));
	id=begin(); port.allowed=false; CHECK(verify(id,password,length)==Status::Denied); deliver(); CHECK(store.load(attempts) && attempts.revision==11);
	port.allowed=true; CHECK(verify(id,password,length)==Status::Ok && !deliver(false) && !owner.authenticated(peer.channel,port.now));
	id=begin(); permitted=false; CHECK(verify(id,password,length)==Status::Denied); deliver(); CHECK(!owner.authenticated(peer.channel,port.now));
	permitted=true; Log reboot(flash,auth); Store reopened(reboot,permit,factory,8); CHECK(reopened.load(attempts) && attempts.remaining==8 && attempts.revision==13);
	// 実KDFと永続試行数を操作予約に結合する。失敗時は予約と物理承認も破棄する。
	Flash reauthFlash; Log reauthLog(reauthFlash,auth); Store reauthStore(reauthLog,permit,factory,8); CHECK(reauthStore.commitInitial(initial.owner,[](){return true;})==C::Saved);
	ManagerHttpCredentialProvider<Store,Port> reauthProvider(owner,coordinator,secrets,reauthStore,port,8); using A=ManagerAttemptResult;
	id=owner.beginLogin(peer.channel,peer.transport,port.now); CHECK(id && reauthProvider.authenticate(peer,id,password,length)==A::Accepted);
	ManagerWriteTarget target{}; CHECK(coordinator.reserveNew(ManagerWriteKind::Reset,peer.channel,peer.transport,port.now,target) && coordinator.physical(1,port.now));
	id=coordinator.beginReauth(target,port.now); CHECK(id && reauthProvider.authenticate(peer,id,password,length-1)!=A::Accepted && !coordinator.reservationValid(target,port.now) && !coordinator.writeActive());
	CHECK(reauthStore.load(attempts) && attempts.remaining==7);
	CHECK(coordinator.reserveNew(ManagerWriteKind::Reset,peer.channel,peer.transport,port.now,target) && coordinator.physical(2,port.now));
	id=coordinator.beginReauth(target,port.now); CHECK(id && reauthProvider.authenticate(peer,id,password,length)==A::Accepted && coordinator.reservationValid(target,port.now));
	CHECK(reauthStore.load(attempts) && attempts.remaining==8); const auto ticket=coordinator.beginWrite(target,peer.transport,port.now);
	CHECK(ticket && coordinator.finishWrite(ticket) && !coordinator.beginWrite(target,peer.transport,port.now));
}
int main(){ testStore(); testHttpCredential(); std::cout<<"owner store PASS\n"; }
