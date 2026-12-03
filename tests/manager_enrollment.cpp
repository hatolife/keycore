#include <manager_enrollment.hpp>
#include <manager_recovery.hpp>
#include <manager_credential_change.hpp>
#include <manager_owner_record_format.hpp>
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <manager_vault_mbedtls.hpp>
#else
#include <openssl/evp.h>
#endif
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
using Aead=VaultMbedTlsAead;
#else
// ホスト専用の独立実装。製品ではMbed TLS接続を使用する。
class Aead {
	struct Context { EVP_CIPHER_CTX* ctx=EVP_CIPHER_CTX_new(); ~Context(){ EVP_CIPHER_CTX_free(ctx); } };
public:
	bool seal(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::uint8_t* out,std::uint8_t* tag){
		Context c; int n=0,m=0; std::uint8_t tail[16]{};
		return c.ctx && EVP_EncryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_EncryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_EncryptUpdate(c.ctx,out,&n,in,32)==1 && n==32 && EVP_EncryptFinal_ex(c.ctx,tail,&m)==1 && m==0 && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_GET_TAG,16,tag)==1;
	}
	bool open(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,const std::uint8_t* tag,std::uint8_t* out){
		Context c; int n=0,m=0; SecretBuffer<16> tail;
		return c.ctx && EVP_DecryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_DecryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_DecryptUpdate(c.ctx,out,&n,in,32)==1 && n==32 && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_SET_TAG,16,const_cast<std::uint8_t*>(tag))==1 && EVP_DecryptFinal_ex(c.ctx,tail.data(),&m)==1 && m==0;
	}
};
#endif
struct Rng { unsigned next=1; unsigned calls=0, failAt=0; bool operator()(std::uint8_t* out,std::size_t size){ if(++calls==failAt){ return false; } for(std::size_t i=0;i<size;++i){ out[i]=static_cast<std::uint8_t>(next++); } return true; } };
bool equal(const SecretBuffer<32>& a,const SecretBuffer<32>& b){ return std::memcmp(a.data(),b.data(),a.size())==0; }
void fill(SecretBuffer<32>& b,std::uint8_t value){ std::memset(b.data(),value,b.size()); }
using S=EnrollmentState; using C=EnrollmentCommit; using P=EnrollmentStoreState;
struct Store {
	P status=P::Virgin;
	C result=C::Saved;
	InitialOwnerRecord saved{};
	unsigned writes=0;
	bool race=false;
	P initialState(){ return status; }
	template<class Guard> C commitInitial(const InitialOwnerRecord& record,Guard guard){
		if(race || status!=P::Virgin){ return C::Conflict; }
		if(!guard()){ return C::Denied; }
		++writes;
		if(result==C::Saved){ saved=record; status=P::Occupied; }
		return result;
	}
};
void testEnrollment(){
	ManagerAccess access({true,true,false}); Store store; Aead aead; Rng rng; ManagerEnrollment<Store,Aead> enrollment(access,store,aead,8);
	const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase"); constexpr std::size_t length=15;
	std::uint32_t time=100; bool connected=true; auto now=[&](){ return time; }; auto live=[&](std::uint64_t c){ return connected && c==1; }; auto permit=[](){ return true; };
	auto begin=[&](bool physical=true,ManagerTransport transport=ManagerTransport::VerifiedHttps){ return enrollment.begin(1,transport,physical,now,live,password,length,ManagerKdfMin,rng); };
	SecretBuffer<32> token,wrong,other; fill(wrong,0xff);
	CHECK(!begin()); CHECK(access.select(ManagerMode::Secure,true)); CHECK(!begin(false)); CHECK(!begin(true,ManagerTransport::Http));
	for(auto status:{P::Occupied,P::Unavailable}){ store.status=status; CHECK(!begin() && !store.writes); }
	store.status=P::Virgin;
	CHECK(begin() && enrollment.state()==S::AwaitRecoveryDelivery && !store.writes); CHECK(!begin());
	CHECK(enrollment.commit(1,now,live,permit)==C::Denied); CHECK(!enrollment.confirmRecovery(1,now,live,wrong.data(),wrong.size()));
	CHECK(!enrollment.takeRecovery(2,now,live,other)); CHECK(enrollment.takeRecovery(1,now,live,token)); CHECK(!enrollment.takeRecovery(1,now,live,other));
	CHECK(!enrollment.confirmRecovery(2,now,live,token.data(),token.size())); CHECK(!enrollment.confirmRecovery(1,now,live,wrong.data(),wrong.size()) && enrollment.state()==S::Aborted && !store.writes);
	CHECK(begin()); CHECK(enrollment.takeRecovery(1,now,live,other) && !equal(token,other)); CHECK(!enrollment.confirmRecovery(1,now,live,token.data(),token.size()));
	CHECK(begin()); CHECK(enrollment.takeRecovery(1,now,live,token)); CHECK(enrollment.confirmRecovery(1,now,live,token.data(),token.size())); CHECK(enrollment.state()==S::Confirmed);
	CHECK(enrollment.commit(1,now,live,permit)==C::Saved && store.writes==1 && enrollment.state()==S::Saved && store.status==P::Occupied);
	CHECK(!begin() && enrollment.commit(1,now,live,permit)==C::Denied && store.writes==1);
	CHECK(store.saved.attempts.credentialGeneration==1 && store.saved.attempts.revision==1 && store.saved.attempts.remaining==8);
	VaultBinding binding; binding.generation=1; std::copy_n(store.saved.keys.data()+6,16,binding.vault.begin()); VaultKeySlots slots;
	CHECK(decodeVaultSlots(slots,binding,store.saved.keys.data(),store.saved.keys.size())); SecretBuffer<32> ownerKey,recoveryKey,dekA,dekB;
	CHECK(verifyManagerCredential(store.saved.credential,1,password,length,&ownerKey)==ManagerVerifyResult::Match);
	CHECK(deriveRecoveryWrappingKey(token,recoveryKey) && unwrapVaultKey(dekA,slots.owner,binding,ownerKey,aead));
	CHECK(unwrapVaultKey(dekB,slots.recovery,vault_recovery_detail::recoveryBinding(binding),recoveryKey,aead) && equal(dekA,dekB));
}
void testInterruptions(){
	ManagerAccess access({true,true,false}); Aead aead; Rng rng; const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase");
	for(unsigned i=0;i<9;++i){
		Store store; ManagerEnrollment<Store,Aead> e(access,store,aead,8); CHECK(access.select(ManagerMode::Secure,true));
		std::uint32_t time=100; bool connected=true; auto now=[&](){ return time; }; auto live=[&](std::uint64_t c){ return connected && c==1; }; SecretBuffer<32> token;
		auto begin=[&](){ return e.begin(1,ManagerTransport::VerifiedHttps,true,now,live,password,15,ManagerKdfMin,rng); };
		CHECK(begin());
		if(i==0){ time+=120000; e.poll(now,live); CHECK(e.state()==S::Aborted); continue; }
		if(i==1){ --time; CHECK(!e.takeRecovery(1,now,live,token) && e.state()==S::Aborted); continue; }
		CHECK(e.takeRecovery(1,now,live,token));
		if(i==2){ connected=false; CHECK(!e.confirmRecovery(1,now,live,token.data(),32) && e.state()==S::Aborted); continue; }
		if(i==3){ access.stop(); CHECK(!e.confirmRecovery(1,now,live,token.data(),32) && e.state()==S::Aborted); continue; }
		CHECK(e.confirmRecovery(1,now,live,token.data(),32));
		unsigned checks=0; auto permit=[&](){ ++checks; return i!=4 && !(i==5 && checks==2); };
		if(i==6){ store.race=true; }
		if(i==7){ store.result=C::Uncertain; }
		if(i==8){ store.result=C::Failed; }
		const auto result=e.commit(1,now,live,permit);
		if(i==7){ CHECK(result==C::Uncertain && e.state()==S::CommitUncertain && !begin()); }
		else if(i==8){ CHECK(result==C::Failed && e.state()==S::Aborted); }
		else if(i==6){ CHECK(result==C::Conflict && e.state()==S::Aborted && !store.writes); }
		else { CHECK(result==C::Denied && e.state()==S::Aborted && !store.writes); }
	}
}
// 全フィールドの比較交換を模擬する。古い世代や試行数の上書きを拒否する。
bool sameSnapshot(const RecoverySnapshot& a,const RecoverySnapshot& b){
	const auto& x=a.owner.credential; const auto& y=b.owner.credential;
	return vault_wrap_detail::same(a.binding,b.binding) && x.generation==y.generation && x.iterations==y.iterations && x.version==y.version && x.salt==y.salt && x.verifier==y.verifier && a.owner.keys==b.owner.keys && a.owner.attempts==b.owner.attempts && a.owner.recoveryAttempts==b.owner.recoveryAttempts;
}
struct RecoveryStore {
	RecoverySnapshot current{};
	C reserveResult=C::Saved,commitResult=C::Saved;
	bool available=true;
	unsigned reserves=0,commits=0;
	bool loadRecovery(RecoverySnapshot& out){ if(!available){ return false; } out=current; return true; }
	template<class Guard> C reserveRecovery(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){
		if(!sameSnapshot(before,current)){ return C::Conflict; }
		if(!guard()){ return C::Denied; }
		if(reserveResult!=C::Saved){ return reserveResult; }
		current=next; ++reserves; return C::Saved;
	}
	template<class Guard> C commitRecovery(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){
		if(!sameSnapshot(before,current)){ return C::Conflict; }
		if(!guard()){ return C::Denied; }
		if(commitResult!=C::Saved){ return commitResult; }
		current=next; ++commits; return C::Saved;
	}
	template<class Guard> C commitChange(const RecoverySnapshot& before,const RecoverySnapshot& next,Guard guard){ return commitRecovery(before,next,guard); }
};
void testRecovery(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession session(access); Store initial; RecoveryStore store; Aead aead; Rng rng;
	const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase");
	const auto* nextPassword=reinterpret_cast<const std::uint8_t*>("new passphrase!");
	std::uint32_t time=100; bool connected=true; auto now=[&](){ return time; }; auto live=[&](std::uint64_t c){ return connected && c==1; }; auto permit=[](){ return true; };
	CHECK(access.select(ManagerMode::Secure,true)); ManagerEnrollment<Store,Aead> e(access,initial,aead,8);
	SecretBuffer<32> previous,next,wrong,output; fill(wrong,0xff);
	CHECK(e.begin(1,ManagerTransport::VerifiedHttps,true,now,live,password,15,ManagerKdfMin,rng));
	CHECK(e.takeRecovery(1,now,live,previous) && e.confirmRecovery(1,now,live,previous.data(),32) && e.commit(1,now,live,permit)==C::Saved);
	store.current.owner=initial.saved; store.current.binding.generation=1; std::copy_n(initial.saved.keys.data()+6,16,store.current.binding.vault.begin());
	CHECK(validRecoverySnapshot(store.current,8)); CHECK(store.current.owner.recoveryAttempts.remaining==8);
	ManagerOwnerImage image; CHECK(encodeManagerOwner(image,store.current,8));
	RecoverySnapshot decoded; CHECK(decodeManagerOwner(decoded,store.current.binding,image.data(),image.size(),8) && sameSnapshot(decoded,store.current));
	for(const auto offset:{0u,4u,5u,6u,13u,62u,70u,71u,79u,80u,85u,102u}){
		auto corrupt=image; corrupt[offset]^=0x80;
		CHECK(!decodeManagerOwner(decoded,store.current.binding,corrupt.data(),corrupt.size(),8) && sameSnapshot(decoded,store.current));
	}
	for(const auto offset:{66u,75u}){
		auto corrupt=image; corrupt[offset]=0;
		CHECK(!decodeManagerOwner(decoded,store.current.binding,corrupt.data(),corrupt.size(),8) && sameSnapshot(decoded,store.current));
	}
	// 形式検査のみでは検証値の改変を検出できない。
	auto tampered=image; tampered[30]^=1;
	CHECK(decodeManagerOwner(decoded,store.current.binding,tampered.data(),tampered.size(),8) && !sameSnapshot(decoded,store.current));
	CHECK(!decodeManagerOwner(decoded,store.current.binding,image.data(),image.size()-1,8));
	auto otherBinding=store.current.binding; ++otherBinding.generation;
	CHECK(!decodeManagerOwner(decoded,otherBinding,image.data(),image.size(),8));
	auto invalid=store.current; invalid.owner.recoveryAttempts.remaining=9;
	const auto unchanged=image; CHECK(!encodeManagerOwner(image,invalid,8) && image==unchanged);
	// 所有者側の試行数枯渇からも独立して復旧できる。
	store.current.owner.attempts.remaining=0;
	const auto original=store.current;
	const auto login=session.beginLogin(1,ManagerTransport::VerifiedHttps,time); CHECK(login && session.complete(1,login,true,time));
	ManagerRecovery<RecoveryStore,Aead> recovery(access,store,aead,8,session);
	auto begin=[&](const SecretBuffer<32>& key,bool physical=true,ManagerTransport transport=ManagerTransport::VerifiedHttps){ return recovery.begin(1,transport,physical,now,live,key,nextPassword,15,ManagerKdfMin,rng); };
	CHECK(!begin(previous,false) && !begin(previous,true,ManagerTransport::Http) && !store.reserves);
	CHECK(!begin(wrong) && recovery.state()==S::Aborted && store.reserves==1 && store.current.owner.recoveryAttempts.remaining==7 && !session.authenticated(1,time));
	CHECK(store.current.owner.credential.verifier==original.owner.credential.verifier && store.current.owner.keys==original.owner.keys);
	CHECK(begin(previous)); CHECK(!begin(previous) && recovery.commit(1,now,live,permit)==C::Denied);
	CHECK(!session.beginLogin(1,ManagerTransport::VerifiedHttps,time));
	ManagerRecovery<RecoveryStore,Aead> concurrent(access,store,aead,8,session);
	CHECK(!concurrent.begin(1,ManagerTransport::VerifiedHttps,true,now,live,previous,password,15,ManagerKdfMin,rng));
	CHECK(!recovery.takeRecovery(2,now,live,output) && recovery.takeRecovery(1,now,live,next) && !recovery.takeRecovery(1,now,live,output));
	CHECK(!recovery.confirmRecovery(2,now,live,next.data(),32)); CHECK(!recovery.confirmRecovery(1,now,live,previous.data(),32) && recovery.state()==S::Aborted && !store.commits);
	CHECK(begin(previous)); CHECK(recovery.takeRecovery(1,now,live,next) && recovery.confirmRecovery(1,now,live,next.data(),32));
	CHECK(recovery.commit(1,now,live,[](){ return false; })==C::Denied && !store.commits);
	CHECK(begin(previous)); CHECK(recovery.takeRecovery(1,now,live,next) && recovery.confirmRecovery(1,now,live,next.data(),32));
	CHECK(recovery.commit(1,now,live,permit)==C::Saved && store.commits==1 && store.current.binding.generation==2 && !session.authenticated(1,time));
	CHECK(store.current.owner.attempts.remaining==8 && store.current.owner.recoveryAttempts.remaining==8 && !equal(previous,next));
	const auto relogin=session.beginLogin(1,ManagerTransport::VerifiedHttps,time); CHECK(relogin); session.lock();
	CHECK(verifyManagerCredential(store.current.owner.credential,2,password,15)==ManagerVerifyResult::Mismatch);
	SecretBuffer<32> ownerKey,oldRecoveryKey,newRecoveryKey,oldDek,newDek,ownerDek;
	VaultKeySlots oldSlots,newSlots;
	CHECK(decodeVaultSlots(oldSlots,original.binding,original.owner.keys.data(),original.owner.keys.size()));
	CHECK(decodeVaultSlots(newSlots,store.current.binding,store.current.owner.keys.data(),store.current.owner.keys.size()));
	CHECK(deriveRecoveryWrappingKey(previous,oldRecoveryKey) && deriveRecoveryWrappingKey(next,newRecoveryKey));
	CHECK(unwrapVaultKey(oldDek,oldSlots.recovery,vault_recovery_detail::recoveryBinding(original.binding),oldRecoveryKey,aead));
	CHECK(!unwrapVaultKey(output,newSlots.recovery,vault_recovery_detail::recoveryBinding(store.current.binding),oldRecoveryKey,aead));
	CHECK(unwrapVaultKey(newDek,newSlots.recovery,vault_recovery_detail::recoveryBinding(store.current.binding),newRecoveryKey,aead) && equal(oldDek,newDek));
	CHECK(verifyManagerCredential(store.current.owner.credential,2,nextPassword,15,&ownerKey)==ManagerVerifyResult::Match);
	CHECK(unwrapVaultKey(ownerDek,newSlots.owner,store.current.binding,ownerKey,aead) && equal(ownerDek,newDek));
	// 再起動後も消費済みの独立試行数を使用する。
	CHECK(!begin(previous) && store.current.owner.recoveryAttempts.remaining==7);
	ManagerRecovery<RecoveryStore,Aead> restarted(access,store,aead,8,session);
	auto beginRestart=[&](){ return restarted.begin(1,ManagerTransport::VerifiedHttps,true,now,live,next,password,15,ManagerKdfMin,rng); };
	CHECK(beginRestart() && restarted.takeRecovery(1,now,live,output)); connected=false; restarted.poll(now,live);
	CHECK(restarted.state()==S::Aborted && store.current.owner.recoveryAttempts.remaining==6 && store.commits==1); connected=true;
	CHECK(beginRestart() && restarted.takeRecovery(1,now,live,output) && restarted.confirmRecovery(1,now,live,output.data(),32));
	++store.current.owner.attempts.revision;
	CHECK(restarted.commit(1,now,live,permit)==C::Conflict && store.commits==1);
	CHECK(beginRestart() && restarted.takeRecovery(1,now,live,output) && restarted.confirmRecovery(1,now,live,output.data(),32));
	store.commitResult=C::Uncertain;
	CHECK(restarted.commit(1,now,live,permit)==C::Uncertain && !beginRestart() && store.commits==1);
	CHECK(!session.beginLogin(1,ManagerTransport::VerifiedHttps,time)); session.lock();
	CHECK(!session.beginLogin(1,ManagerTransport::VerifiedHttps,time));
	store.current.owner.recoveryAttempts.remaining=0;
	ManagerRecovery<RecoveryStore,Aead> exhausted(access,store,aead,8,session);
	CHECK(!exhausted.begin(1,ManagerTransport::VerifiedHttps,true,now,live,next,password,15,ManagerKdfMin,rng));
}
void testChange(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession session(access); Store initial; RecoveryStore store; Aead aead; Rng rng;
	const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase");
	const auto* nextPassword=reinterpret_cast<const std::uint8_t*>("new passphrase!");
	std::uint32_t time=100; bool connected=true; auto now=[&](){ return time; }; auto live=[&](std::uint64_t c){ return connected && c==1; }; auto permit=[](){ return true; };
	CHECK(access.select(ManagerMode::Secure,true)); ManagerEnrollment<Store,Aead> e(access,initial,aead,8);
	SecretBuffer<32> previous,next,oldKey,wrong,output; fill(wrong,0xff);
	CHECK(e.begin(1,ManagerTransport::VerifiedHttps,true,now,live,password,15,ManagerKdfMin,rng));
	CHECK(e.takeRecovery(1,now,live,previous) && e.confirmRecovery(1,now,live,previous.data(),32) && e.commit(1,now,live,permit)==C::Saved);
	store.current.owner=initial.saved; store.current.binding.generation=1; std::copy_n(initial.saved.keys.data()+6,16,store.current.binding.vault.begin());
	const auto original=store.current;
	ManagerCredentialChange<RecoveryStore,Aead> change(access,store,aead,8,session);
	unsigned locks=0; auto lockSecrets=[&](){ ++locks; session.lock(); };
	auto begin=[&](SecretBuffer<32>& key){ return change.begin(1,ManagerTransport::VerifiedHttps,now,live,key,nextPassword,15,ManagerKdfMin,rng,lockSecrets); };
	auto key=[&](){ CHECK(verifyManagerCredential(original.owner.credential,1,password,15,&oldKey)==ManagerVerifyResult::Match); };
	auto auth=[&](std::uint64_t target){
		const auto login=session.beginLogin(1,ManagerTransport::VerifiedHttps,time); CHECK(login && session.complete(1,login,true,time));
		const auto id=session.beginReauth(1,ManagerOperation::ChangeOwnerAuthentication,target,time); CHECK(id && session.complete(1,id,true,time)); key();
	};
	key(); CHECK(!begin(oldKey) && !vault_wrap_detail::nonzero(oldKey) && !locks && !store.commits);
	auth(2); CHECK(!begin(oldKey) && !locks);
	auth(1); CHECK(!begin(wrong) && !vault_wrap_detail::nonzero(wrong) && locks==1 && !store.commits);
	auth(1); time+=30000; CHECK(!begin(oldKey) && locks==1);
	auth(1); CHECK(begin(oldKey) && !vault_wrap_detail::nonzero(oldKey) && locks==2);
	CHECK(!session.beginLogin(1,ManagerTransport::VerifiedHttps,time));
	CHECK(change.commit(1,now,live,permit)==C::Denied && !store.commits);
	CHECK(!change.takeRecovery(2,now,live,output) && change.takeRecovery(1,now,live,next));
	CHECK(!change.takeRecovery(1,now,live,output) && !change.confirmRecovery(2,now,live,next.data(),32));
	CHECK(!change.confirmRecovery(1,now,live,previous.data(),32) && change.state()==S::Aborted && sameSnapshot(store.current,original));
	auth(1); CHECK(begin(oldKey) && change.takeRecovery(1,now,live,next) && change.confirmRecovery(1,now,live,next.data(),32));
	CHECK(change.commit(1,now,live,[](){ return false; })==C::Denied && sameSnapshot(store.current,original));
	auth(1); CHECK(begin(oldKey) && change.takeRecovery(1,now,live,next)); connected=false; change.poll(now,live); connected=true;
	CHECK(change.state()==S::Aborted && sameSnapshot(store.current,original));
	auth(1); CHECK(begin(oldKey) && change.takeRecovery(1,now,live,next) && change.confirmRecovery(1,now,live,next.data(),32));
	CHECK(change.commit(1,now,live,permit)==C::Saved && store.commits==1 && store.current.binding.generation==2 && !session.authenticated(1,time));
	CHECK(store.current.owner.attempts.remaining==8 && store.current.owner.recoveryAttempts.remaining==8 && !equal(previous,next));
	CHECK(verifyManagerCredential(store.current.owner.credential,2,password,15)==ManagerVerifyResult::Mismatch);
	SecretBuffer<32> ownerKey,oldRecoveryKey,newRecoveryKey,oldDek,newDek,ownerDek;
	VaultKeySlots oldSlots,newSlots;
	CHECK(decodeVaultSlots(oldSlots,original.binding,original.owner.keys.data(),original.owner.keys.size()));
	CHECK(decodeVaultSlots(newSlots,store.current.binding,store.current.owner.keys.data(),store.current.owner.keys.size()));
	CHECK(deriveRecoveryWrappingKey(previous,oldRecoveryKey) && deriveRecoveryWrappingKey(next,newRecoveryKey));
	CHECK(unwrapVaultKey(oldDek,oldSlots.recovery,vault_recovery_detail::recoveryBinding(original.binding),oldRecoveryKey,aead));
	CHECK(!unwrapVaultKey(output,newSlots.recovery,vault_recovery_detail::recoveryBinding(store.current.binding),oldRecoveryKey,aead));
	CHECK(unwrapVaultKey(newDek,newSlots.recovery,vault_recovery_detail::recoveryBinding(store.current.binding),newRecoveryKey,aead) && equal(oldDek,newDek));
	CHECK(verifyManagerCredential(store.current.owner.credential,2,nextPassword,15,&ownerKey)==ManagerVerifyResult::Match);
	CHECK(unwrapVaultKey(ownerDek,newSlots.owner,store.current.binding,ownerKey,aead) && equal(ownerDek,newDek));
}
int main(){ testEnrollment(); testInterruptions(); testRecovery(); testChange(); std::cout<<"manager enrollment tests PASS\n"; }
