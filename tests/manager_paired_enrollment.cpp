#include "manager_paired_enrollment.hpp"
#include "manager_paired_vault_service.hpp"
#include "manager_http_inventory.hpp"
#include "manager_inventory_fixture.hpp"
#include "manager_http_enrollment.hpp"
#include "manager_http_credential_change.hpp"
#include "manager_http_credential_provider.hpp"
#include "manager_http_vault_unlock.hpp"
#include <keycore/manager_http_owner_auth.hpp>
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
// 同じペアストアを初回登録・再起動後のログイン・解除で使用する。物理Flashと独立アンカーは模擬する。
void testPairedHttp(){
	using H=ManagerHttpStatus; using T=ManagerTransport; using M=ManagerMode;
	constexpr std::size_t N=1024,Capacity=960; using Pair=ManagerPairedLog<252,N+61,256,Flash<512>,Auth,Flash<1280>,Auth,Anchor>;
	Flash<512> of; Flash<1280> df; Auth oa,da; oa.key.fill(0x42); da.key.fill(0x34); Anchor anchor; bool factoryVirgin=true,permitted=true;
	auto factory=[&](){ return factoryVirgin; }; auto permit=[&](){ return permitted; }; auto yes=[](){ return true; };
	const std::array<VaultSnapshotSpec,2> specs{{{1,Capacity},{4,4}}}; const std::uint8_t bytes[]={4,5,6,7}; const VaultSnapshot<N,2>::Records records{{{1,reinterpret_cast<const std::uint8_t*>(beforeDoc),sizeof(beforeDoc)-1},{4,bytes,4}}};
	const char* password="test passphrase"; SecretBuffer<32> recovery;
	struct Port {
		std::uint32_t now=100,generation=0; bool live=true; Rng rng;
		std::uint32_t clock(){ return now; }
		bool connected(std::uint64_t channel,std::uint32_t gen){ return live && channel==1 && generation==gen; }
		bool connected(const ManagerHttpPeer& p){ return connected(p.channel,p.generation); }
		bool authenticationPermitted(const ManagerHttpPeer& p){ return connected(p); }
		bool random(std::uint8_t* p,std::size_t n){ return rng(p,n); }
		bool writeReady(){ return true; }
		bool writePermitted(){ return live; }
	};
	{
		Pair pair(of,oa,df,da,anchor); ManagerPairedEnrollmentStore<Pair,decltype(permit),decltype(factory)> initial(pair,permit,factory,8);
		ManagerAccess access({true,true,false}); CHECK(access.select(M::Secure,true)); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); VaultMbedTlsAead aead; Port port; port.generation=access.generation();
		using Policy=ManagerPairedInitialPolicy<N,2>; ManagerEnrollment<decltype(initial),VaultMbedTlsAead,Policy> enroll(access,initial,aead,8,Policy(specs,records,7));
		ManagerHttpEnrollment<decltype(enroll),decltype(initial),Port> http(access,owner,coordinator,enroll,initial,port,ManagerKdfMin);
		const ManagerHttpRoute routes[]={http.route()}; ManagerHttpRouter<1> router(access,routes); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,0};
		SecretBuffer<128> out; std::size_t written=0;
		auto call=[&](const char* path,const std::uint8_t* p,std::size_t n){ ++peer.connection; return router.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(p),n}},peer,port.now,out.data(),out.size(),written); };
		auto ack=[&](){ CHECK(router.responseComplete(peer.connection,true,port.now)); out.clear(); };
		CHECK(call("/api/v1/owner-enrollment-prepare",nullptr,0)==H::Ok && written==8); SecretBuffer<23> begin; std::copy_n(out.data(),8,begin.data()); std::memcpy(begin.data()+8,password,15); ack(); CHECK(coordinator.physical(1,port.now));
		CHECK(call("/api/v1/owner-enrollment-begin",begin.data(),begin.size())==H::Ok && written==32); std::copy_n(out.data(),32,recovery.data()); ack();
		SecretBuffer<40> confirm; std::copy_n(begin.data(),8,confirm.data()); std::copy_n(recovery.data(),32,confirm.data()+8); begin.clear();
		CHECK(call("/api/v1/owner-enrollment-confirm",confirm.data(),confirm.size())==H::Ok && written==8); confirm.clear(); std::array<std::uint8_t,8> target{}; std::copy_n(out.data(),8,target.begin()); ack(); CHECK(coordinator.physical(2,port.now));
		CHECK(call("/api/v1/owner-enrollment-commit",target.data(),target.size())==H::Ok && out.data()[0]==1 && !anchor.writes); ack(); http.advance();
		CHECK(anchor.writes==1 && initial.initialState()==S::Occupied && !owner.authenticated(1,port.now));
		CHECK(call("/api/v1/owner-enrollment-status",target.data(),target.size())==H::Ok && out.data()[0]==2); ack(); factoryVirgin=false;
	}
	// 再起動後の新規セッションでペア画像を認証し、専用ログインと解除を別々に行う。
	Pair reboot(of,oa,df,da,anchor); ManagerPairedOwnerView<Pair> ownerView(reboot); ManagerPairedDataView<Pair> dataView(reboot);
	using Owner=ManagerOwnerStore<decltype(ownerView),decltype(permit),decltype(factory)>; Owner store(ownerView,permit,factory,8); RecoverySnapshot saved; CHECK(store.loadRecovery(saved));
	ManagerAccess access({true,true,false}); CHECK(access.select(M::Secure,true)); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle secrets(access,owner); Port port; port.generation=access.generation(); VaultMbedTlsAead aead;
	using VaultService=ManagerPairedVaultService<N,2,Capacity,1,Pair,decltype(permit),decltype(factory),Port>;
	{
		ManagerOwnerSession other(access);
		VaultService foreign(access,other,coordinator,secrets,port,reboot,permit,factory,8,specs,7); CHECK(!foreign.ready());
		const auto hold=coordinator.beginFido(); CHECK(hold);
		VaultService blocked(access,owner,coordinator,secrets,port,reboot,permit,factory,8,specs,7); CHECK(!blocked.ready());
		CHECK(coordinator.finishFido(hold));
	}
	VaultService provider(access,owner,coordinator,secrets,port,reboot,permit,factory,8,specs,7); CHECK(provider.ready());
	auto now=[&](){ return port.now; };
	ManagerInventoryHttpRoute<Capacity,VaultService,decltype(now),VaultMbedTlsAead,Rng> inventory(access,owner,secrets,provider,now,aead,port.rng);
	ManagerHttpOwnerAuth<decltype(provider)> auth(access,owner,provider); ManagerHttpVaultUnlock<decltype(provider),VaultMbedTlsAead> unlock(access,owner,secrets,provider,aead);
	const ManagerHttpRoute routes[]={auth.route(),unlock.route(),inventory.route()}; ManagerHttpRouter<3> router(access,routes); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,0};
	std::uint8_t out[Capacity+4]{}; std::size_t written=0;
	auto call=[&](const char* path,const char* p=nullptr,std::size_t n=0){ ++peer.connection; return router.dispatch({true,{path,std::strlen(path)},{p,n}},peer,port.now,out,sizeof(out),written); };
	auto ack=[&](bool success=true){ return router.responseComplete(peer.connection,success,port.now); };
	auto login=[&](bool correct){ CHECK(call("/api/v1/owner-login-begin")==H::Ok && written==4); SecretBuffer<19> body; std::copy_n(out,4,body.data()); CHECK(ack()); std::memcpy(body.data()+4,password,15); if(!correct){ body.data()[4]^=1; } auto r=call("/api/v1/owner-authenticate",reinterpret_cast<const char*>(body.data()),body.size()); ack(); return r; };
	const auto dataBefore=df.bytes; CHECK(call("/api/v1/vault-unlock",password,15)==H::Denied); ack(); CHECK(login(false)==H::Denied);
	ManagerAttemptRecord attempts; CHECK(store.load(attempts) && attempts.remaining==7 && attempts.revision==2);
	CHECK(login(true)==H::Ok && owner.authenticated(1,port.now) && !secrets.managerLease(1,port.now)); CHECK(store.load(attempts) && attempts.remaining==8 && attempts.revision==4);
	CHECK(call("/api/v1/vault-unlock",password,15)==H::Ok && ack() && secrets.managerLease(1,port.now));
	VaultPairedSnapshotStore<N,2,Pair,decltype(factory)> vault(dataView,factory,specs,saved.binding.vault,7); std::uint32_t generation=0; VaultSnapshot<N,2>::Records views{}; SecretBuffer<N> plain;
	CHECK(secrets.withManagerKey(1,[&](){return port.now;},yes,[&](const SecretBuffer<32>& key){ return vault.load(plain,generation,key,aead,yes); }));
	CHECK(generation==1 && vault.decode(views,plain) && views[1].size==4 && std::equal(bytes,bytes+4,views[1].data) && df.bytes==dataBefore); plain.clear();
	// I3: ひとつの登録済みペアから認証・台帳閲覧・再認証・保存を結合する。
	const auto* inventoryPath="/api/v1/inventory-read";
	auto view=[&](std::uint8_t revision,const char* expected){
		CHECK(call(inventoryPath)==H::Ok && written>4 && out[0]==revision && out[1]==0 && out[2]==0 && out[3]==0);
		auto has=[&](const char* key){ return std::search(out+4,out+written,key,key+std::strlen(key))!=out+written; };
		CHECK(has(expected) && !has("bindings") && !has("key_check") && !has("credential_id") && !has("user_handle"));
		CHECK(ack()); std::memset(out,0,sizeof(out));
	};
	view(1,"example.invalid");
	const auto fido=coordinator.beginFido(); CHECK(fido);
	CHECK(call(inventoryPath)!=H::Ok && written==0); ack(); CHECK(coordinator.finishFido(fido));
	// 復旧資料に渡すのは公開台帳だけ。通常の保存庫解除では輸出不可。
	unsigned seals=0;
	auto projection=[&](const SecretBuffer<Capacity>& input,std::size_t n,auto guard){
		CHECK(guard() && n>0 && n<=Capacity);
		auto has=[&](const char* key){ return std::search(input.data(),input.data()+n,key,key+std::strlen(key))!=input.data()+n; };
		CHECK(has("example.invalid") && !has("key_check") && !has("bindings") && !has("credential_id") && !has("user_handle"));
		++seals; return guard();
	};
	auto target=provider.prepareExport(peer,1); CHECK(target.target);
	CHECK(!provider.sealExport(peer,target,aead,projection) && !seals);
	target=provider.prepareExport(peer,1); CHECK(target.target);
	auto other=target; ++other.target; CHECK(!provider.beginExportReauth(peer,other));
	const auto attempt=provider.beginExportReauth(peer,target); CHECK(attempt);
	SecretBuffer<19> response;
	for(unsigned i=0;i<4;++i){ response.data()[i]=static_cast<std::uint8_t>(attempt>>(8*i)); }
	std::memcpy(response.data()+4,password,15);
	CHECK(call("/api/v1/owner-authenticate",reinterpret_cast<const char*>(response.data()),response.size())==H::Ok && ack());
	response.clear();
	CHECK(!provider.sealExport(peer,other,aead,projection) && provider.sealExport(peer,target,aead,projection) && seals==1);
	CHECK(!provider.sealExport(peer,target,aead,projection) && seals==1);
	// 再認証と独立した公開メタデータ編集。保存庫世代を比較し、操作中に接続を失ったら保存しない。
	std::array<char,33> id{}; std::fill_n(id.begin(),32,'1'); const std::uint8_t note[]="verified";
	const auto previous=anchor.current.data;
	auto lose=[&](std::uint8_t* p,std::size_t n){ port.live=false; return port.rng(p,n); };
	CHECK(provider.editMetadata(peer,1,id,note,8,nullptr,0,now,aead,lose)!=W::Saved);
	CHECK(anchor.current.data==previous); router.channelClosed(1,port.now); CHECK(!secrets.managerLease(1,port.now)); port.live=true;
	CHECK(login(true)==H::Ok && call("/api/v1/vault-unlock",password,15)==H::Ok && ack()); view(1,"example.invalid");
	std::array<char,48> edit{}; edit[0]=1; std::copy_n(id.begin(),32,edit.begin()+4); edit[36]=8;
	std::memcpy(edit.data()+40,note,8); const auto* editPath="/api/v1/inventory-metadata-edit";
	CHECK(call(editPath,edit.data(),edit.size())==H::Ok && ack() && anchor.current.data.revision==2);
	CHECK(call(editPath,edit.data(),edit.size())==H::Conflict); ack(); view(2,"verified");
	CHECK(call("/api/v1/owner-logout")==H::Ok && ack() && !secrets.managerLease(1,port.now));
	CHECK(call(inventoryPath)!=H::Ok && written==0); ack();
	CHECK(login(true)==H::Ok); CHECK(call(inventoryPath)!=H::Ok && written==0); ack();
	CHECK(call("/api/v1/vault-unlock",password,15)==H::Ok && ack()); view(2,"verified");
	CHECK(call(inventoryPath)==H::Ok); port.live=false; CHECK(!router.permit(peer,port.now) && !ack());
	CHECK(!secrets.managerLease(1,port.now)); router.channelClosed(1,port.now); port.live=true;
	CHECK(login(true)==H::Ok && call("/api/v1/vault-unlock",password,15)==H::Ok && ack());
	CHECK(call("/api/v1/vault-lock")==H::Ok && ack() && !secrets.managerLease(1,port.now));
	CHECK(call("/api/v1/vault-unlock",password,15)==H::Ok && !ack(false) && !owner.authenticated(1,port.now) && !secrets.managerLease(1,port.now));
	CHECK(login(true)==H::Ok); CHECK(call("/api/v1/vault-unlock",password,15)==H::Ok && ack()); router.channelClosed(1,port.now); CHECK(!owner.authenticated(1,port.now) && !secrets.managerLease(1,port.now));
	// 旧アンカーに合わないデータ画像を読めても認証済み所有者画像として扱わない。
	df.bytes[0][0]^=1; df.bytes[1][0]^=1; CHECK(!store.loadRecovery(saved) && store.initialState()==S::Unavailable);
	VaultService damaged(access,owner,coordinator,secrets,port,reboot,permit,factory,8,specs,7); CHECK(!damaged.ready());
	CHECK(access.select(M::Basic,true) && !provider.ready());
	CHECK(access.select(M::Secure,true) && !provider.ready());
}
// 復旧HTTPを実暗号とペア保存に接続し、試行消費と確定の両方を配送後に実行する。
void testRecoveryHttp(bool changing=false){
	using H=ManagerHttpStatus; using T=ManagerTransport; using M=ManagerMode;
	Flash<512> of; Flash<256> df; Auth oa,da; oa.key.fill(0x42); da.key.fill(0x34); Anchor anchor; Pair pair(of,oa,df,da,anchor);
	bool virgin=true; auto factory=[&](){return virgin;}; auto yes=[](){return true;};
	ManagerPairedOwnerView<Pair> view(pair); ManagerOwnerStore<decltype(view),decltype(yes),decltype(factory)> store(view,yes,factory,8);
	ManagerPairedEnrollmentStore<Pair,decltype(yes),decltype(factory)> initial(pair,yes,factory,8);
	ManagerAccess access({true,true,false}); CHECK(access.select(M::Secure,true)); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle secrets(access,owner); VaultMbedTlsAead aead;
	const std::array<VaultSnapshotSpec,2> specs{{{1,3},{4,4}}}; const std::uint8_t bytes[]={4,5,6,7}; const VaultSnapshot<32,2>::Records records{{{1,nullptr,0},{4,bytes,4}}};
	using Policy=ManagerPairedInitialPolicy<32,2>; ManagerEnrollment<decltype(initial),VaultMbedTlsAead,Policy> enroll(access,initial,aead,8,Policy(specs,records,7));
	struct Port {
		std::uint32_t now=100,generation=0; bool ready=true,permitted=true,live=true; Rng rng;
		std::uint32_t clock(){ return now; }
		bool connected(std::uint64_t c,std::uint32_t g){ return live && c==1 && g==generation; }
		bool random(std::uint8_t* p,std::size_t n){ return rng(p,n); }
		bool writeReady(){ return ready; }
		bool writePermitted(){ return permitted; }
	} port; port.generation=access.generation();
	const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase"); const auto* nextPassword=reinterpret_cast<const std::uint8_t*>("next passphrase"); auto now=[&](){return port.now;}; auto live=[](std::uint64_t c){return c==1;};
	SecretBuffer<32> previous,next,wrapping,dek,actual; CHECK(enroll.begin(1,T::VerifiedHttps,true,now,live,password,15,ManagerKdfMin,port.rng) && enroll.takeRecovery(1,now,live,previous) && enroll.confirmRecovery(1,now,live,previous.data(),32) && enroll.commit(1,now,live,yes)==C::Saved); virgin=false;
	RecoverySnapshot saved; VaultKeySlots slots; CHECK(store.loadRecovery(saved) && decodeVaultSlots(slots,saved.binding,saved.owner.keys.data(),saved.owner.keys.size()) && verifyManagerCredential(saved.owner.credential,1,password,15,&wrapping)==ManagerVerifyResult::Match && unwrapVaultKey(dek,slots.owner,saved.binding,wrapping,aead));
	const auto dataBefore=df.bytes; const auto dataAnchor=anchor.current.data;
	if(changing){
		using Store=decltype(store);
		ManagerCredentialChange<Store,VaultMbedTlsAead> change(access,store,aead,8,owner);
		ManagerHttpCredentialChange<Store,VaultMbedTlsAead,Port> api(access,coordinator,secrets,change,store,port,ManagerKdfMin);
		const ManagerHttpRoute routes[]={api.route()}; ManagerHttpRouter<1> router(access,routes);
		ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,0}; SecretBuffer<64> out;
		std::size_t written=0; std::array<std::uint8_t,8> id{}; std::uint64_t event=0;
		auto call=[&](const char* path,const std::uint8_t* p=nullptr,std::size_t n=0){ ++peer.connection; return router.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(p),n}},peer,port.now,out.data(),out.size(),written); };
		auto ack=[&](bool ok=true){ CHECK(router.responseComplete(peer.connection,ok,port.now)==ok); out.clear(); };
		auto login=[&](){
			CHECK(store.loadRecovery(saved)); ManagerAttemptBudget<Store> budget(store,8);
			const auto attempt=owner.beginLogin(1,T::VerifiedHttps,port.now);
			CHECK(attempt && authenticateManagerCredential(owner,budget,1,attempt,now,live,saved.owner.credential,password,15)==ManagerAttemptResult::Accepted);
		};
		auto prepare=[&](){
			login(); CHECK(call("/api/v1/owner-change-prepare")==H::Ok && written==8);
			std::copy_n(out.data(),8,id.begin()); ack();
		};
		auto begin=[&](unsigned length=15,bool good=true,bool same=false){
			SecretBuffer<39> body; std::copy(id.begin(),id.end(),body.data());
			body.data()[8]=static_cast<std::uint8_t>(length); std::copy_n(password,15,body.data()+9);
			if(!good){ body.data()[9]^=1; }
			std::copy_n(same?password:nextPassword,15,body.data()+24);
			return call("/api/v1/owner-change-begin",body.data(),body.size());
		};
		auto status=[&](unsigned value){ CHECK(call("/api/v1/owner-change-status",id.data(),8)==H::Ok && written==1 && out.data()[0]==value); ack(); };
		auto trial=[&](){
			prepare(); CHECK(coordinator.physical(++event,port.now) && begin()==H::Ok); ack(); api.advance(); status(5);
			CHECK(!owner.authenticated(1,port.now) && !owner.beginLogin(1,T::VerifiedHttps,port.now));
		};
		auto token=[&](){
			CHECK(call("/api/v1/owner-change-token",id.data(),8)==H::Ok && written==32);
			std::copy_n(out.data(),32,next.data()); ack();
		};
		auto confirm=[&](bool good=true){
			SecretBuffer<40> body; std::copy(id.begin(),id.end(),body.data()); std::copy_n(next.data(),32,body.data()+8);
			if(!good){ body.data()[8]^=1; }
			const auto result=call("/api/v1/owner-change-confirm",body.data(),40);
			if(good){ CHECK(result==H::Ok && written==8 && !std::equal(id.begin(),id.end(),out.data())); std::copy_n(out.data(),8,id.begin()); }
			else{ CHECK(result==H::Denied); }
			ack(good);
		};
		auto commit=[&](){ return call("/api/v1/owner-change-commit",id.data(),8); };
		CHECK(call("/api/v1/owner-change-prepare")==H::Denied); ack(false);
		prepare(); CHECK(begin()==H::Denied); ack(false);
		prepare(); owner.lock(); api.poll(); CHECK(!coordinator.physicalTarget(port.now).target);
		prepare(); CHECK(coordinator.physical(++event,port.now) && begin()==H::Ok); ack();
		owner.lock(); const auto other=owner.beginLogin(1,T::VerifiedHttps,port.now); CHECK(other && owner.complete(1,other,true,port.now));
		api.advance(); CHECK(owner.authenticated(1,port.now) && !coordinator.writeActive());
		owner.lock();
		prepare(); CHECK(coordinator.physical(++event,port.now) && begin(128)==H::Invalid); ack(false);
		prepare(); CHECK(coordinator.physical(++event,port.now) && begin(15,true,true)==H::Invalid); ack(false);
		prepare(); CHECK(coordinator.physical(++event,port.now) && begin()==H::Ok); ack(false); api.advance();
		CHECK(!owner.authenticated(1,port.now) && store.loadRecovery(saved) && saved.owner.attempts.remaining==8 && saved.binding.generation==1);
		prepare(); CHECK(coordinator.physical(++event,port.now) && begin(15,false)==H::Ok); ack(); api.advance(); status(3);
		CHECK(store.loadRecovery(saved) && saved.owner.recoveryAttempts.remaining==8 && saved.owner.attempts.remaining==7 && saved.binding.generation==1);
		trial(); token(); confirm(false);
		trial(); token(); confirm(); CHECK(commit()==H::Denied); ack(false);
		trial(); token(); confirm(); CHECK(coordinator.physical(++event,port.now) && commit()==H::Ok); ack(false); api.advance();
		CHECK(store.loadRecovery(saved) && saved.binding.generation==1);
		trial(); token(); confirm(); CHECK(coordinator.physical(++event,port.now) && commit()==H::Ok); ack(); api.advance(); status(2);
		CHECK(store.loadRecovery(saved) && saved.binding.generation==2 && saved.owner.recoveryAttempts.remaining==8 && saved.owner.attempts.remaining==8);
		CHECK(df.bytes==dataBefore && anchor.current.data==dataAnchor && !owner.authenticated(1,port.now));
		CHECK(decodeVaultSlots(slots,saved.binding,saved.owner.keys.data(),saved.owner.keys.size()));
		CHECK(verifyManagerCredential(saved.owner.credential,2,password,15,nullptr)==ManagerVerifyResult::Mismatch);
		CHECK(verifyManagerCredential(saved.owner.credential,2,nextPassword,15,&wrapping)==ManagerVerifyResult::Match);
		CHECK(unwrapVaultKey(actual,slots.owner,saved.binding,wrapping,aead) && std::equal(dek.data(),dek.data()+32,actual.data()));
		CHECK(deriveRecoveryWrappingKey(previous,wrapping) && !unwrapVaultKey(actual,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),wrapping,aead));
		CHECK(deriveRecoveryWrappingKey(next,wrapping) && unwrapVaultKey(actual,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),wrapping,aead) && std::equal(dek.data(),dek.data()+32,actual.data()));
		return;
	}
	ManagerRecovery<decltype(store),VaultMbedTlsAead> recovery(access,store,aead,8,owner); ManagerHttpRecovery<decltype(recovery),decltype(store),Port> api(access,coordinator,secrets,recovery,store,port,ManagerKdfMin);
	const ManagerHttpRoute routes[]={api.route()}; ManagerHttpRouter<1> router(access,routes); ManagerHttpPeer peer{1,access.generation(),T::VerifiedHttps,true,0}; SecretBuffer<128> out; std::size_t written=0; std::array<std::uint8_t,8> id{}; std::uint64_t event=0;
	auto call=[&](const char* path,const std::uint8_t* p=nullptr,std::size_t n=0){ ++peer.connection; return router.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(p),n}},peer,port.now,out.data(),out.size(),written); };
	auto ack=[&](bool ok=true){ CHECK(router.responseComplete(peer.connection,ok,port.now)==ok); out.clear(); };
	auto prepare=[&](){ CHECK(call("/api/v1/owner-recovery-prepare")==H::Ok && written==8); std::copy_n(out.data(),8,id.begin()); ack(); CHECK(coordinator.physicalTarget(port.now).kind==ManagerWriteKind::RecoverOwner); };
	auto begin=[&](bool good=true){ SecretBuffer<55> body; std::copy(id.begin(),id.end(),body.data()); std::copy_n(previous.data(),32,body.data()+8); if(!good){ body.data()[8]^=1; } std::copy_n(nextPassword,15,body.data()+40); return call("/api/v1/owner-recovery-begin",body.data(),body.size()); };
	auto status=[&](unsigned expected){ CHECK(call("/api/v1/owner-recovery-status",id.data(),8)==H::Ok && written==1 && out.data()[0]==expected); ack(); };
	auto trial=[&](){ prepare(); CHECK(coordinator.physical(++event,port.now) && begin()==H::Ok && out.data()[0]==1); ack(); api.advance(); status(5); CHECK(!owner.beginLogin(1,T::VerifiedHttps,port.now)); };
	auto token=[&](){ CHECK(call("/api/v1/owner-recovery-token",id.data(),8)==H::Ok && written==32); std::copy_n(out.data(),32,next.data()); ack(); };
	auto confirm=[&](){ SecretBuffer<40> body; std::copy(id.begin(),id.end(),body.data()); std::copy_n(next.data(),32,body.data()+8); CHECK(call("/api/v1/owner-recovery-confirm",body.data(),40)==H::Ok && written==8 && !std::equal(id.begin(),id.end(),out.data())); std::copy_n(out.data(),8,id.begin()); ack(); };
	auto commit=[&](){ return call("/api/v1/owner-recovery-commit",id.data(),8); };
	const auto writes=anchor.writes; prepare(); CHECK(begin()==H::Denied); ack(false); CHECK(anchor.writes==writes);
	prepare(); CHECK(coordinator.physical(++event,port.now) && begin()==H::Ok); api.advance(); CHECK(anchor.writes==writes); ack(false); api.advance(); CHECK(anchor.writes==writes && !coordinator.writeActive());
	prepare(); CHECK(coordinator.physical(++event,port.now) && begin(false)==H::Ok); ack(); port.ready=false; api.advance(); status(1); CHECK(anchor.writes==writes); port.ready=true; api.advance(); status(3);
	CHECK(store.loadRecovery(saved) && saved.owner.recoveryAttempts.remaining==7 && saved.owner.attempts.remaining==8 && saved.binding.generation==1);
	trial(); token(); confirm(); CHECK(commit()==H::Denied); ack(false); CHECK(store.loadRecovery(saved) && saved.owner.recoveryAttempts.remaining==6 && saved.binding.generation==1);
	trial(); token(); const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido)); api.poll(); CHECK(owner.beginLogin(1,T::VerifiedHttps,port.now)); owner.lock();
	trial(); token(); confirm(); CHECK(coordinator.physical(++event,port.now) && commit()==H::Ok); ack(false); api.advance(); CHECK(store.loadRecovery(saved) && saved.binding.generation==1 && saved.owner.recoveryAttempts.remaining==4);
	trial(); token(); confirm(); CHECK(coordinator.physical(++event,port.now) && commit()==H::Ok); ack(); api.advance(); status(2);
	CHECK(store.loadRecovery(saved) && saved.binding.generation==2 && saved.owner.recoveryAttempts.remaining==8 && saved.owner.attempts.remaining==8 && !owner.authenticated(1,port.now));
	CHECK(df.bytes==dataBefore && anchor.current.data==dataAnchor && decodeVaultSlots(slots,saved.binding,saved.owner.keys.data(),saved.owner.keys.size()));
	CHECK(verifyManagerCredential(saved.owner.credential,2,password,15,nullptr)==ManagerVerifyResult::Mismatch && verifyManagerCredential(saved.owner.credential,2,nextPassword,15,&wrapping)==ManagerVerifyResult::Match && unwrapVaultKey(actual,slots.owner,saved.binding,wrapping,aead) && !std::memcmp(dek.data(),actual.data(),32));
	CHECK(deriveRecoveryWrappingKey(previous,wrapping) && !unwrapVaultKey(actual,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),wrapping,aead));
	CHECK(deriveRecoveryWrappingKey(next,wrapping) && unwrapVaultKey(actual,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),wrapping,aead) && !std::memcmp(dek.data(),actual.data(),32));
	// 復旧開始時には所有者と両鍵リースを失効させる。試行書込みの許可がなければ残数を変更しない。
	std::copy_n(next.data(),32,previous.data()); const auto after=anchor.writes;
	const auto login=owner.beginLogin(1,T::VerifiedHttps,port.now); CHECK(login && owner.complete(1,login,true,port.now));
	auto load=[&](SecretBuffer<32>& key){ std::copy_n(dek.data(),32,key.data()); return true; };
	CHECK(secrets.configureFeature(true,false,{1000,2000}) && secrets.unlockFeature(1,now,yes,load) && secrets.unlockManager(1,now,yes,load));
	prepare(); CHECK(coordinator.physical(++event,port.now) && begin()==H::Ok && !owner.authenticated(1,port.now) && !secrets.managerLease(1,port.now) && !secrets.withFeatureKey(now,yes,[](const SecretBuffer<32>&){return true;}));
	ack(); port.permitted=false; api.advance(); status(3); port.permitted=true; CHECK(anchor.writes==after);
	prepare(); CHECK(coordinator.physical(++event,port.now) && begin()==H::Ok); ack(); port.now+=30000; api.advance(); CHECK(anchor.writes==after && !coordinator.writeActive());
	trial(); peer.channel=2; CHECK(call("/api/v1/owner-recovery-token",id.data(),8)==H::Denied); ack(false); peer.channel=1;
	CHECK(call("/api/v1/owner-recovery-token",id.data(),8)==H::Ok && written==32); ack(false);
	CHECK(call("/api/v1/owner-recovery-token",id.data(),8)==H::Denied); ack(false); CHECK(store.loadRecovery(saved) && saved.binding.generation==2 && saved.owner.recoveryAttempts.remaining==7);
	trial(); token(); CHECK(call("/api/v1/owner-recovery-token",id.data(),8)!=H::Ok); ack(false); CHECK(store.loadRecovery(saved) && saved.binding.generation==2 && saved.owner.recoveryAttempts.remaining==6);
	// 結果不明時は同一実行中の復旧を再試行できない。
	prepare(); CHECK(coordinator.physical(++event,port.now) && begin()==H::Ok); ack(); anchor.result=OwnerAnchorWrite::Uncertain; api.advance(); status(4); CHECK(call("/api/v1/owner-recovery-prepare")==H::Denied); ack(false); CHECK(!owner.beginLogin(1,T::VerifiedHttps,port.now));
}
int main(){ testRecoveryHttp(true); testRecoveryHttp(); testPairedHttp(); testPairedEnrollment(); std::cout<<"paired enrollment PASS\n"; }
