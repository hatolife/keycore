#include "manager_paired_enrollment.hpp"
#include "manager_vault_anchored_snapshot.hpp"
#include "manager_credential_change.hpp"
#include "manager_credential_auth.hpp"
#include "manager_vault_mbedtls.hpp"
#include <mbedtls/md.h>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Auth {
	std::array<std::uint8_t,32> key{};
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0; }
};
template<std::size_t N> struct Flash {
	std::array<std::array<std::uint8_t,N>,2> bytes;
	Flash(){ for(auto& x:bytes){ x.fill(0xff); } }
	bool read(unsigned s,std::size_t p,std::uint8_t* out,std::size_t n){ if(s>=2 || p>=N || n!=256 || p%256 || n>N-p){ return false; } std::copy_n(bytes[s].data()+p,n,out); return true; }
	bool erase(unsigned s){ if(s>=2){ return false; } bytes[s].fill(0xff); return true; }
	bool program(unsigned s,std::size_t p,const std::uint8_t* in,std::size_t n){
		if(s>=2 || p>=N || n!=256 || p%256 || n>N-p){ return false; }
		for(std::size_t i=0;i<n;++i){ if((bytes[s][p+i]&in[i])!=in[i]){ return false; } bytes[s][p+i]&=in[i]; } return true;
	}
};
struct Anchor {
	ManagerPairAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved; unsigned writes=0;
	bool load(ManagerPairAnchor& out){ out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const ManagerPairAnchor& before,const ManagerPairAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		++writes; if(result==OwnerAnchorWrite::Saved){ current=after; } return result;
	}
};
struct Rng { unsigned next=1; bool operator()(std::uint8_t* out,std::size_t n){ for(std::size_t i=0;i<n;++i){ out[i]=static_cast<std::uint8_t>(next++); } return true; } };
using Pair=ManagerPairedLog<252,93,256,Flash<512>,Auth,Flash<256>,Auth,Anchor>;
using W=OwnerLogWrite; using C=EnrollmentCommit; using S=EnrollmentStoreState;
void testPairedEnrollment(){
	Flash<512> of; Flash<256> df; Auth oa,da; oa.key.fill(0x42); da.key.fill(0x34); Anchor anchor; Pair pair(of,oa,df,da,anchor);
	bool virgin=true,permitted=true; auto factory=[&](){ return virgin; }; auto permit=[&](){ return permitted; }; auto yes=[](){ return true; };
	ManagerPairedOwnerView<Pair> ownerView(pair); ManagerPairedDataView<Pair> dataView(pair);
	using Owner=ManagerOwnerStore<decltype(ownerView),decltype(permit),decltype(factory)>;
	using Initial=ManagerPairedEnrollmentStore<Pair,decltype(permit),decltype(factory)>;
	Owner owner(ownerView,permit,factory,8); Initial initial(pair,permit,factory,8);
	ManagerOwnerImage ownerImage{}; Pair::Payload image; CHECK(ownerView.append(nullptr,ownerImage,yes)==W::Denied && dataView.append(nullptr,image.data,yes)==W::Denied);
	CHECK(initial.initialState()==S::Virgin && !anchor.writes);
	ManagerAccess access({true,true,false}); CHECK(access.select(ManagerMode::Secure,true)); VaultMbedTlsAead aead; Rng rng;
	const std::array<VaultSnapshotSpec,2> specs{{{1,3},{4,4}}}; const std::uint8_t bytes[]={4,5,6,7}; const VaultSnapshot<32,2>::Records records{{{1,nullptr,0},{4,bytes,4}}};
	using Policy=ManagerPairedInitialPolicy<32,2>; ManagerEnrollment<Initial,VaultMbedTlsAead,Policy> enroll(access,initial,aead,8,Policy(specs,records,7));
	const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase"); const auto* newPassword=reinterpret_cast<const std::uint8_t*>("new passphrase!");
	std::uint32_t time=100; auto now=[&](){ return time; }; auto live=[](std::uint64_t c){ return c==1; };
	SecretBuffer<32> token,oldKey,dek,plain,other; auto begin=[&](){ return enroll.begin(1,ManagerTransport::VerifiedHttps,true,now,live,password,15,ManagerKdfMin,rng); };
	CHECK(begin() && enroll.takeRecovery(1,now,live,token)); CHECK(!enroll.confirmRecovery(1,now,live,other.data(),other.size()) && !anchor.writes);
	CHECK(begin() && enroll.takeRecovery(1,now,live,token) && enroll.confirmRecovery(1,now,live,token.data(),token.size()));
	permitted=false; CHECK(enroll.commit(1,now,live,yes)==C::Denied && !anchor.writes && initial.initialState()==S::Virgin); permitted=true;
	CHECK(begin() && enroll.takeRecovery(1,now,live,token) && enroll.confirmRecovery(1,now,live,token.data(),token.size()));
	CHECK(enroll.commit(1,now,live,yes)==C::Saved && anchor.writes==1 && initial.initialState()==S::Occupied); virgin=false;
	RecoverySnapshot saved; CHECK(owner.loadRecovery(saved)); CHECK(saved.binding.generation==1 && saved.owner.attempts.remaining==8);
	VaultKeySlots slots; CHECK(decodeVaultSlots(slots,saved.binding,saved.owner.keys.data(),saved.owner.keys.size()));
	CHECK(verifyManagerCredential(saved.owner.credential,1,password,15,&oldKey)==ManagerVerifyResult::Match && unwrapVaultKey(dek,slots.owner,saved.binding,oldKey,aead));
	CHECK(deriveRecoveryWrappingKey(token,other) && unwrapVaultKey(plain,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),other,aead) && mbedtls_ct_memcmp(dek.data(),plain.data(),32)==0);
	VaultPairedSnapshotStore<32,2,Pair,decltype(factory)> vault(dataView,factory,specs,saved.binding.vault,7);
	std::uint32_t generation=0; VaultSnapshot<32,2>::Records views{};
	CHECK(vault.load(plain,generation,dek,aead,yes) && generation==1 && vault.decode(views,plain) && views[0].size==0 && views[1].size==4 && std::equal(bytes,bytes+4,views[1].data));
	const auto dataBefore=df.bytes; ManagerAttemptBudget<Owner> budget(owner,8); CHECK(budget.attempt(yes,[](std::uint32_t){ return ManagerVerifyResult::Mismatch; })==ManagerAttemptResult::Rejected);
	CHECK(df.bytes==dataBefore && anchor.current.data.revision==1); CHECK(budget.attempt(yes,[](std::uint32_t){ return ManagerVerifyResult::Match; })==ManagerAttemptResult::Accepted);
	const auto ownerBefore=of.bytes; const std::uint8_t replacement[]={9,8}; const VaultSnapshot<32,2>::Records updated{{{1,replacement,2},{4,bytes,4}}};
	CHECK(vault.replace(1,dek,updated,aead,rng,yes)==W::Saved && of.bytes==ownerBefore && anchor.current.data.revision==2);
	// 通常の資格情報変更は既存状態機械を使い、DEKとデータ画像を維持する。
	ManagerOwnerSession session(access); const auto login=session.beginLogin(1,ManagerTransport::VerifiedHttps,time); CHECK(login && authenticateManagerCredential(session,budget,1,login,now,live,saved.owner.credential,password,15)==ManagerAttemptResult::Accepted);
	const auto reauth=session.beginReauth(1,ManagerOperation::ChangeOwnerAuthentication,1,time); CHECK(reauth && authenticateManagerCredential(session,budget,1,reauth,now,live,saved.owner.credential,password,15,&oldKey)==ManagerAttemptResult::Accepted);
	ManagerCredentialChange<Owner,VaultMbedTlsAead> change(access,owner,aead,8,session); const auto oldData=df.bytes; const auto oldAnchor=anchor.current.data;
	CHECK(change.begin(1,ManagerTransport::VerifiedHttps,now,live,oldKey,newPassword,15,ManagerKdfMin,rng,[&](){ session.lock(); }));
	CHECK(change.takeRecovery(1,now,live,token) && change.confirmRecovery(1,now,live,token.data(),token.size()) && change.commit(1,now,live,yes)==C::Saved);
	CHECK(df.bytes==oldData && anchor.current.data==oldAnchor && owner.loadRecovery(saved) && saved.binding.generation==2);
	CHECK(verifyManagerCredential(saved.owner.credential,2,newPassword,15,&oldKey)==ManagerVerifyResult::Match && decodeVaultSlots(slots,saved.binding,saved.owner.keys.data(),saved.owner.keys.size()) && unwrapVaultKey(other,slots.owner,saved.binding,oldKey,aead) && mbedtls_ct_memcmp(dek.data(),other.data(),32)==0);
	CHECK(vault.load(plain,generation,other,aead,yes) && generation==2 && vault.decode(views,plain) && views[0].size==2 && std::equal(replacement,replacement+2,views[0].data));
	// 独立復旧キーからの認証変更も同じDEKとデータ画像を維持する。
	ManagerRecovery<Owner,VaultMbedTlsAead> recovery(access,owner,aead,8,session); SecretBuffer<32> recoveredToken;
	CHECK(recovery.begin(1,ManagerTransport::VerifiedHttps,true,now,live,token,password,15,ManagerKdfMin,rng));
	CHECK(recovery.takeRecovery(1,now,live,recoveredToken) && recovery.confirmRecovery(1,now,live,recoveredToken.data(),recoveredToken.size()) && recovery.commit(1,now,live,yes)==C::Saved);
	CHECK(df.bytes==oldData && anchor.current.data==oldAnchor && owner.loadRecovery(saved) && saved.binding.generation==3);
	CHECK(deriveRecoveryWrappingKey(recoveredToken,oldKey) && decodeVaultSlots(slots,saved.binding,saved.owner.keys.data(),saved.owner.keys.size()) && unwrapVaultKey(other,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),oldKey,aead) && mbedtls_ct_memcmp(dek.data(),other.data(),32)==0);
	CHECK(vault.load(plain,generation,other,aead,yes) && generation==2);
	// 保存結果不明は同じPairに接続する両Viewへ伝わる。再構築するまで読出し・更新を拒否する。
	anchor.result=OwnerAnchorWrite::Uncertain; CHECK(vault.replace(2,dek,records,aead,rng,yes)==W::Uncertain);
	CHECK(!owner.loadRecovery(saved) && owner.initialState()==S::Unavailable && !vault.load(plain,generation,dek,aead,yes));
	CHECK(ownerView.append(&ownerImage,ownerImage,yes)==W::Uncertain && dataView.append(&image.data,image.data,yes)==W::Uncertain);
	Pair reboot(of,oa,df,da,anchor); ManagerPairedOwnerView<Pair> o2(reboot); ManagerPairedDataView<Pair> d2(reboot); Owner reopened(o2,permit,factory,8); VaultPairedSnapshotStore<32,2,Pair,decltype(factory)> v2(d2,factory,specs,saved.binding.vault,7);
	CHECK(reopened.loadRecovery(saved) && saved.binding.generation==3 && v2.load(plain,generation,dek,aead,yes) && generation==2);
}
int main(){ testPairedEnrollment(); std::cout<<"paired enrollment PASS\n"; }
