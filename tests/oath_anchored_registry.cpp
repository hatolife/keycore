#include <manager_vault_anchored_snapshot.hpp>
#include <bound_registry_records.hpp>
#include <registry_vault.hpp>
#include <vault_key.hpp>
#include <record_output.hpp>
#include <paired_data_transition.hpp>
#include <paired_rekey.hpp>
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <manager_vault_mbedtls.hpp>
#include <mbedtls/md.h>
#else
#include <openssl/evp.h>
#include <openssl/hmac.h>
#endif
#include <cstdlib>
#include <cstring>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
constexpr std::size_t N=1536,Page=256,Frame=1792;
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
using Aead=VaultMbedTlsAead;
#else
// ホスト側の独立したAES-256-GCM実装で保存形式を検証する。
class Aead {
	struct Context { EVP_CIPHER_CTX* ctx=EVP_CIPHER_CTX_new(); ~Context(){ EVP_CIPHER_CTX_free(ctx); } };
public:
	bool seal(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::uint8_t* out,std::uint8_t* tag){ return seal(key,nonce,aad,size,in,32,out,tag); }
	bool open(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,const std::uint8_t* tag,std::uint8_t* out){ return open(key,nonce,aad,size,in,32,tag,out); }
	bool seal(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::size_t length,std::uint8_t* out,std::uint8_t* tag){
		Context c; int n=0,m=0; std::uint8_t tail[16]{};
		return c.ctx && EVP_EncryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_EncryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_EncryptUpdate(c.ctx,out,&n,in,static_cast<int>(length))==1 && n==static_cast<int>(length) && EVP_EncryptFinal_ex(c.ctx,tail,&m)==1 && m==0 && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_GET_TAG,16,tag)==1;
	}
	bool open(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::size_t length,const std::uint8_t* tag,std::uint8_t* out){
		Context c; int n=0,m=0; SecretBuffer<16> tail;
		return c.ctx && EVP_DecryptInit_ex(c.ctx,EVP_aes_256_gcm(),nullptr,key,nonce)==1 && EVP_DecryptUpdate(c.ctx,nullptr,&n,aad,static_cast<int>(size))==1 && EVP_DecryptUpdate(c.ctx,out,&n,in,static_cast<int>(length))==1 && n==static_cast<int>(length) && EVP_CIPHER_CTX_ctrl(c.ctx,EVP_CTRL_GCM_SET_TAG,16,const_cast<std::uint8_t*>(tag))==1 && EVP_DecryptFinal_ex(c.ctx,tail.data(),&m)==1 && m==0;
	}
};
#endif
struct Auth {
	std::array<std::uint8_t,32> key{};
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
		const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0;
#else
		unsigned len=0; return HMAC(EVP_sha256(),key.data(),static_cast<int>(key.size()),p,n,out,&len) && len==32;
#endif
	}
};
// Flashと信頼済みアンカーの電断境界だけを模擬する。実機の巻戻し耐性を保証しない。
struct Flash {
	std::array<std::array<std::uint8_t,Frame>,2> slots{};
	std::size_t budget=Frame;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* out,std::size_t n){ if(s>=2 || off>Frame || n>Frame-off){ return false; } std::copy_n(slots[s].data()+off,n,out); return true; }
	bool erase(unsigned s){ if(s>=2){ return false; } slots[s].fill(0xff); return true; }
	bool program(unsigned s,std::size_t off,const std::uint8_t* p,std::size_t n){
		if(s>=2 || off%Page || n!=Page || off>Frame-Page){ return false; }
		for(std::size_t i=0;i<n;++i){ auto& b=slots[s][off+i]; if(!budget || (b&p[i])!=p[i]){ return false; } --budget; b&=p[i]; } return true;
	}
};
struct Anchor {
	OwnerAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved; bool uncertainSaved=false;
	bool load(OwnerAnchor& out){ out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const OwnerAnchor& before,const OwnerAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		if(result==OwnerAnchorWrite::Saved || (result==OwnerAnchorWrite::Uncertain && uncertainSaved)){ current=after; }
		return result;
	}
};
// 再試行でもテスト用nonceを使い回さない。製品乱数源ではない。
struct Rng { std::uint64_t next=1; bool operator()(std::uint8_t* p,std::size_t n){ if(n!=12 && n!=16 && n!=32){ return false; } std::fill_n(p,n,0); for(unsigned i=0;i<8;++i){ p[i]=static_cast<std::uint8_t>(next>>(8*i)); } ++next; return true; } };
struct Virgin { bool& value; bool operator()(){ return value; } };
using Log=ManagerOwnerAnchoredLog<N+61,Page,Flash,Auth,Anchor>;
using Store=VaultAnchoredSnapshotStore<N,4,Page,Flash,Auth,Anchor,Virgin>;
using Registry=OathBoundRegistryRecords<2,4>;
using W=OwnerLogWrite;
static_assert(Log::recordBytes()==Frame,"test frame size");
void testRegistry(){
	Flash flash; Auth auth; auth.key.fill(0x42); Anchor anchor; Rng rng; Aead aead; bool virgin=false,permit=true;
	SecretBuffer<32> root,dek; std::memset(root.data(),0x11,32); std::array<std::uint8_t,16> vaultId{}; vaultId.fill(7);
	const OathVaultKey key(vaultId,20); CHECK(key.derive(dek,root));
	const std::array<VaultSnapshotSpec,4> specs{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes},{4,OathBindingImage<4>::Bytes}}};
	const Registry registry({0x53533434u,5,44,0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))});
	const auto guard=[&](){ return permit; }; using Vault=OathRegistryVault<N,2,Store,Aead,Rng,decltype(guard),Registry>;
	Log log(flash,auth,anchor); Store store(log,{virgin},specs,vaultId,20); Vault vault(store,dek,aead,rng,guard,registry);
	CHECK(vault.provisionEmpty({{1,2,3,4}})==W::Denied && !anchor.current.revision);
	virgin=true; CHECK(vault.provisionEmpty({{1,2,3,4}})==W::Saved && anchor.current.revision==1); virgin=false;
	CHECK(vault.provisionEmpty({{1,2,3,4}})==W::Denied); { Vault wrong(store,root,aead,rng,guard,registry); CHECK(!wrong.verify()); }
	SecretBuffer<OathRecordBytes> record; auto* p=record.data(); p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(OathKind::Hotp); p[7]=6; p[10]=20; p[14]=1; p[288]='a'; std::memcpy(p+544,"12345678901234567890",20);
	std::uint64_t id=0; flash.budget=Frame; CHECK(vault.insert(1,record,id)==W::Saved && id==1); flash.budget=Frame; CHECK(vault.setBinding(2,0,3,id)==W::Saved);
	const auto baseline=flash; const auto saved=anchor;
	const auto get=[&](Vault& v,std::uint32_t& code,unsigned& digits){
		OathRecordOutput output; OathClock clock;
		return output.get(v,clock,id,OathOutput::Display,{true,true},100,[](std::uint64_t,OathOutput,OathEvidence& e){ e={true,true,true,true,false}; return true; },[&](std::uint64_t,OathOutput){ return permit; },[](std::uint8_t,const std::uint8_t*,std::size_t,std::uint64_t counter,unsigned,std::uint32_t& out){ out=123456u+static_cast<std::uint32_t>(counter); return true; },code,digits);
	};
	const auto check=[&](Vault& v,std::uint32_t generation,std::uint64_t counter){
		OathKeyBindings<4> map; std::uint32_t actual=0; CHECK(v.readBindings(map,actual) && actual==generation && map.lookup(0,3)==id);
		CHECK(v.withRecord(id,[&](const std::uint8_t* data,std::size_t size,std::uint64_t g){ OathRecordView r; return g==generation && viewOathRecord(data,size,r,true) && r.counter==counter; }));
	};
	// 全書込み中断位置で、確定前にはコードを返さず、旧カウンターと割当を復元する。
	for(std::size_t cut=0;cut<=Frame;++cut){
		auto f=baseline; auto h=saved; f.budget=cut; Log writer(f,auth,h); Store s(writer,{virgin},specs,vaultId,20); Vault v(s,dek,aead,rng,guard,registry);
		std::uint32_t code=99; unsigned digits=0; const bool committed=cut==Frame; CHECK(get(v,code,digits)==committed); CHECK(code==(committed?123456u:99u) && digits==(committed?6u:0u));
		Log reboot(f,auth,h); Store restored(reboot,{virgin},specs,vaultId,20); Vault after(restored,dek,aead,rng,guard,registry); check(after,committed?4:3,committed?1:0);
	}
	// アンカーの応答が失われた場合は、確定済みか否かにかかわらずコードを返さない。
	for(bool committed:{false,true}){
		auto f=baseline; auto h=saved; f.budget=Frame; h.result=OwnerAnchorWrite::Uncertain; h.uncertainSaved=committed;
		Log writer(f,auth,h); Store s(writer,{virgin},specs,vaultId,20); Vault v(s,dek,aead,rng,guard,registry); std::uint32_t code=99; unsigned digits=0;
		CHECK(!get(v,code,digits) && code==99 && !digits && !v.verify());
		Log reboot(f,auth,h); Store restored(reboot,{virgin},specs,vaultId,20); Vault after(restored,dek,aead,rng,guard,registry); check(after,committed?4:3,committed?1:0);
	}
	flash.budget=Frame; std::uint32_t code=99; unsigned digits=0; CHECK(get(vault,code,digits) && code==123456 && digits==6); check(vault,4,1);
	{ auto f=baseline; Log reboot(f,auth,anchor); Store restored(reboot,{virgin},specs,vaultId,20); Vault after(restored,dek,aead,rng,guard,registry); CHECK(!after.verify()); }
	flash.budget=Frame; CHECK(vault.erase(4,id)==W::Saved); OathKeyBindings<4> map; std::uint32_t generation=0; CHECK(vault.readBindings(map,generation) && generation==5 && !map.lookup(0,3) && !vault.withRecord(id,[](auto,auto,auto){ return true; }));
	for(const auto& slot:flash.slots){ CHECK(std::search(slot.begin(),slot.end(),p+544,p+564)==slot.end()); }
}
struct PairAnchor {
	ManagerPairAnchor current{}; bool uncertain=false,committed=false;
	bool load(ManagerPairAnchor& out){ out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const ManagerPairAnchor& before,const ManagerPairAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; } if(!guard()){ return OwnerAnchorWrite::Denied; }
		if(!uncertain || committed){ current=after; } if(uncertain){ return OwnerAnchorWrite::Uncertain; } return OwnerAnchorWrite::Saved;
	}
};
void testPair(){
	using Codec=OathPairedData<64,N>; using Pair=ManagerPairedLog<252,Codec::Image{}.size(),Page,Flash,Auth,Flash,Auth,PairAnchor>;
	Flash ownerFlash,dataFlash; Auth ownerAuth,dataAuth; ownerAuth.key.fill(0x42); dataAuth.key.fill(0x43); PairAnchor anchor; Rng rng; Aead aead; bool virgin=true,permit=true;
	Pair pair(ownerFlash,ownerAuth,dataFlash,dataAuth,anchor); const auto guard=[&](){ return permit; };
	SecretBuffer<32> root,newRoot,dek,newDek; std::memset(root.data(),0x11,32); std::memset(newRoot.data(),0x22,32);
	std::array<std::uint8_t,16> vaultId{}; vaultId.fill(7); const VaultDataBinding gb{vaultId,10,1},ob{vaultId,20,1};
	const std::array<VaultSnapshotSpec,1> gs{{{1,8}}}; const std::array<VaultSnapshotSpec,4> os{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes},{4,OathBindingImage<4>::Bytes}}};
	VaultSnapshot<64,1> gf(gs); VaultSnapshot<N,4> of(os); const std::uint8_t value[]={1,2,3}; const VaultSnapshot<64,1>::Records gr{{{1,value,3}}};
	const Registry registry({0x53533434u,5,44,0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))});
	Pair::Payload first; first.owner.fill(0x31);
	CHECK((prepareOathPairedData<64,N>(first.data,gb,ob,root,gf,gr,of,{{1,2,3,4}},registry,aead,rng,guard)));
	// 初回登録の途中では所有者側も公開しない。
	for(std::size_t cut:{std::size_t(0),Frame-1,Frame}){
		auto f=ownerFlash,d=dataFlash; auto h=anchor; d.budget=cut; Pair writer(f,ownerAuth,d,dataAuth,h); CHECK(writer.append(nullptr,first,guard)==(cut==Frame?W::Saved:W::Failed));
		Pair restored(f,ownerAuth,d,dataAuth,h); Pair::Payload image; CHECK(restored.load(image)==(cut==Frame?OwnerLogState::Ready:OwnerLogState::Empty));
	}
	CHECK(pair.append(nullptr,first,guard)==W::Saved); virgin=false;
	using GV=OathPairedDataView<Pair,64,N,false>; using OV=OathPairedDataView<Pair,64,N,true>;
	GV gv(pair); OV ov(pair); using GS=OathPairedSnapshotStore<64,N,1,Pair,Virgin,false>; using OS=OathPairedSnapshotStore<64,N,4,Pair,Virgin,true>;
	GS general(gv,{virgin},gs,vaultId,10); OS oath(ov,{virgin},os,vaultId,20); CHECK(OathVaultKey(vaultId,20).derive(dek,root));
	using Vault=OathRegistryVault<N,2,OS,Aead,Rng,decltype(guard),Registry>; Vault vault(oath,dek,aead,rng,guard,registry);
	CHECK(vault.verify()); SecretBuffer<64> plain; std::uint32_t gen=0; CHECK(general.load(plain,gen,root,aead,guard) && gen==1);
	SecretBuffer<OathRecordBytes> record; auto* p=record.data(); p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(OathKind::Hotp); p[7]=6; p[10]=20; p[14]=1; p[288]='a'; std::memcpy(p+544,"12345678901234567890",20);
	std::uint64_t id=0; dataFlash.budget=Frame; CHECK(vault.insert(1,record,id)==W::Saved && id==1); dataFlash.budget=Frame; CHECK(vault.setBinding(2,0,3,id)==W::Saved);
	Pair::Payload current; CHECK(pair.load(current)==OwnerLogState::Ready && current.owner==first.owner); Codec::General beforeGeneral{},afterGeneral{}; Codec::Oath beforeOath{},afterOath{};
	CHECK(Codec::decode(first.data,beforeGeneral,beforeOath) && Codec::decode(current.data,afterGeneral,afterOath) && beforeGeneral==afterGeneral && beforeOath!=afterOath);
	// 一般データ更新と所有者側だけの資格情報更新でOATH暗号文を保持する。
	const std::uint8_t changedValue[]={4,5}; const VaultSnapshot<64,1>::Records changedRecords{{{1,changedValue,2}}}; dataFlash.budget=Frame;
	CHECK(general.replace(1,root,changedRecords,aead,rng,guard)==W::Saved);
	CHECK(pair.load(current)==OwnerLogState::Ready && current.owner==first.owner && Codec::decode(current.data,beforeGeneral,beforeOath) && beforeOath==afterOath);
	Pair::Payload credential=current; credential.owner.fill(0x32); ownerFlash.budget=Frame; CHECK(pair.append(&current,credential,guard)==W::Saved && pair.load(current)==OwnerLogState::Ready && current.data==credential.data && current.owner==credential.owner);
	const auto transform=[](auto&,const auto&,const auto&){ return true; }; auto latest=ob; latest.generation=3; auto latestGeneral=gb; latestGeneral.generation=2; Pair::Payload next=current; next.owner.fill(0x33);
	CHECK((!rekeyOathPairedData<64,N>(next.data,current.data,latestGeneral,ob,root,newRoot,gf,of,registry,aead,rng,transform,guard)) && next.data==current.data);
	CHECK((rekeyOathPairedData<64,N>(next.data,current.data,latestGeneral,latest,root,newRoot,gf,of,registry,aead,rng,transform,guard)));
	CHECK(OathVaultKey(vaultId,20).derive(newDek,newRoot));
	// データ書込み中断時は旧所有者・旧一般データ・旧OATH画像を一括復元する。
	for(std::size_t cut:{std::size_t(0),std::size_t(256),Frame-1,Frame}){
		auto f=ownerFlash,d=dataFlash; auto h=anchor; f.budget=Frame; d.budget=cut; Pair writer(f,ownerAuth,d,dataAuth,h); CHECK(writer.append(&current,next,guard)==(cut==Frame?W::Saved:W::Failed));
		Pair restored(f,ownerAuth,d,dataAuth,h); Pair::Payload image; CHECK(restored.load(image)==OwnerLogState::Ready && image.owner==(cut==Frame?next.owner:current.owner) && image.data==(cut==Frame?next.data:current.data));
	}
	for(bool committed:{false,true}){
		auto f=ownerFlash,d=dataFlash; auto h=anchor; f.budget=d.budget=Frame; h.uncertain=true; h.committed=committed; Pair writer(f,ownerAuth,d,dataAuth,h); CHECK(writer.append(&current,next,guard)==W::Uncertain && writer.commitUncertain());
		Pair restored(f,ownerAuth,d,dataAuth,h); Pair::Payload image; CHECK(restored.load(image)==OwnerLogState::Ready && image.owner==(committed?next.owner:current.owner) && image.data==(committed?next.data:current.data));
	}
	ownerFlash.budget=dataFlash.budget=Frame; CHECK(pair.append(&current,next,guard)==W::Saved);
	CHECK(!vault.verify()); Vault changed(oath,newDek,aead,rng,guard,registry); OathKeyBindings<4> map; CHECK(changed.readBindings(map,gen) && gen==4 && map.lookup(0,3)==id);
	CHECK(!general.load(plain,gen,root,aead,guard) && general.load(plain,gen,newRoot,aead,guard) && gen==3);
}
void testEnrollment(){
	using Codec=OathPairedData<64,N>; using Pair=ManagerPairedLog<252,Codec::Image{}.size(),Page,Flash,Auth,Flash,Auth,PairAnchor>;
	Flash ownerFlash,dataFlash; Auth ownerAuth,dataAuth; ownerAuth.key.fill(0x42); dataAuth.key.fill(0x43); PairAnchor anchor; Rng rng; Aead aead; bool virgin=true,permit=true;
	Pair pair(ownerFlash,ownerAuth,dataFlash,dataAuth,anchor); const auto factory=[&](){ return virgin; }; const auto allowed=[&](){ return permit; };
	using Initial=ManagerPairedEnrollmentStore<Pair,decltype(allowed),decltype(factory)>; Initial initial(pair,allowed,factory,8);
	const std::array<VaultSnapshotSpec,1> gs{{{1,8}}}; const std::array<VaultSnapshotSpec,4> os{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes},{4,OathBindingImage<4>::Bytes}}};
	const std::uint8_t value[]={1,2,3}; const VaultSnapshot<64,1>::Records gr{{{1,value,3}}}; const Registry registry({0x53533434u,5,44,0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))});
	using Policy=OathPairedInitialPolicy<64,N,1,2,4>; ManagerAccess access({true,true,false}); CHECK(access.select(ManagerMode::Secure,true));
	ManagerEnrollment<Initial,Aead,Policy> enrollment(access,initial,aead,8,Policy(gs,gr,10,os,{{1,2,3,4}},20,registry));
	const auto* password=reinterpret_cast<const std::uint8_t*>("test passphrase"); const auto* changedPassword=reinterpret_cast<const std::uint8_t*>("new passphrase!");
	const auto clock=[](){ return 100u; }; const auto live=[](std::uint64_t channel){ return channel==1; }; const auto begin=[&](){ return enrollment.begin(1,ManagerTransport::VerifiedHttps,true,clock,live,password,15,ManagerKdfMin,rng); };
	using C=EnrollmentCommit; using S=EnrollmentStoreState; SecretBuffer<32> token,wrong,wrap,root,recovered,dek;
	CHECK(begin() && enrollment.takeRecovery(1,clock,live,token) && !enrollment.confirmRecovery(1,clock,live,wrong.data(),wrong.size()) && initial.initialState()==S::Virgin);
	CHECK(begin() && enrollment.takeRecovery(1,clock,live,token) && enrollment.confirmRecovery(1,clock,live,token.data(),token.size()));
	permit=false; CHECK(enrollment.commit(1,clock,live,allowed)==C::Denied && initial.initialState()==S::Virgin && !anchor.current.owner.revision && !anchor.current.data.revision); permit=true;
	CHECK(begin() && enrollment.takeRecovery(1,clock,live,token) && enrollment.confirmRecovery(1,clock,live,token.data(),token.size()) && enrollment.commit(1,clock,live,allowed)==C::Saved);
	virgin=false; CHECK(initial.initialState()==S::Occupied && anchor.current.owner.revision==1 && anchor.current.data.revision==1);
	ManagerPairedOwnerView<Pair> ownerView(pair); using Owner=ManagerOwnerStore<decltype(ownerView),decltype(allowed),decltype(factory)>; Owner owner(ownerView,allowed,factory,8); RecoverySnapshot saved; CHECK(owner.loadRecovery(saved));
	VaultKeySlots slots; CHECK(decodeVaultSlots(slots,saved.binding,saved.owner.keys.data(),saved.owner.keys.size()));
	CHECK(verifyManagerCredential(saved.owner.credential,1,password,15,&wrap)==ManagerVerifyResult::Match && unwrapVaultKey(root,slots.owner,saved.binding,wrap,aead));
	CHECK(deriveRecoveryWrappingKey(token,wrap) && unwrapVaultKey(recovered,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),wrap,aead) && mbedtls_ct_memcmp(root.data(),recovered.data(),32)==0);
	const auto vaultId=saved.binding.vault; const OathVaultKey key(vaultId,20); CHECK(key.derive(dek,root));
	OathPairedDataView<Pair,64,N,false> gv(pair); OathPairedDataView<Pair,64,N,true> ov(pair);
	OathPairedSnapshotStore<64,N,1,Pair,decltype(factory),false> general(gv,factory,gs,vaultId,10);
	using OS=OathPairedSnapshotStore<64,N,4,Pair,decltype(factory),true>; OS oath(ov,factory,os,vaultId,20); using Vault=OathRegistryVault<N,2,OS,Aead,Rng,decltype(allowed),Registry>; Vault vault(oath,dek,aead,rng,allowed,registry);
	SecretBuffer<64> plain; std::uint32_t generation=0; CHECK(general.load(plain,generation,root,aead,allowed) && generation==1 && vault.verify());
	OathKeyBindings<4> map; CHECK(vault.readBindings(map,generation) && generation==1 && !map.lookup(0,3));
	SecretBuffer<OathRecordBytes> record; auto* p=record.data(); p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(OathKind::Hotp); p[7]=6; p[10]=20; p[14]=1; p[288]='a'; std::memcpy(p+544,"12345678901234567890",20);
	std::uint64_t id=0; dataFlash.budget=Frame; CHECK(vault.insert(1,record,id)==W::Saved); dataFlash.budget=Frame; CHECK(vault.setBinding(2,0,3,id)==W::Saved);
	// 既存の復旧状態機械はルート鍵を維持し、資格情報だけを更新する。
	const auto before=dataFlash.slots; const auto dataAnchor=anchor.current.data; ownerFlash.budget=Frame; ManagerOwnerSession session(access); ManagerRecovery<Owner,Aead> recovery(access,owner,aead,8,session); SecretBuffer<32> nextToken;
	CHECK(recovery.begin(1,ManagerTransport::VerifiedHttps,true,clock,live,token,changedPassword,15,ManagerKdfMin,rng));
	CHECK(recovery.takeRecovery(1,clock,live,nextToken) && recovery.confirmRecovery(1,clock,live,nextToken.data(),nextToken.size()) && recovery.commit(1,clock,live,allowed)==C::Saved);
	CHECK(dataFlash.slots==before && anchor.current.data==dataAnchor && owner.loadRecovery(saved) && saved.binding.generation==2);
	CHECK(decodeVaultSlots(slots,saved.binding,saved.owner.keys.data(),saved.owner.keys.size()) && verifyManagerCredential(saved.owner.credential,2,changedPassword,15,&wrap)==ManagerVerifyResult::Match && unwrapVaultKey(recovered,slots.owner,saved.binding,wrap,aead) && mbedtls_ct_memcmp(root.data(),recovered.data(),32)==0);
	CHECK(deriveRecoveryWrappingKey(token,wrap) && !unwrapVaultKey(recovered,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),wrap,aead));
	CHECK(deriveRecoveryWrappingKey(nextToken,wrap) && unwrapVaultKey(recovered,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),wrap,aead) && mbedtls_ct_memcmp(root.data(),recovered.data(),32)==0);
	CHECK(key.derive(dek,recovered) && vault.readBindings(map,generation) && generation==3 && map.lookup(0,3)==id);
	// 実資格情報画像と最新の両保存庫からルート鍵交換候補を作る。
	OathRecordOutput output; OathClock time; std::uint32_t code=0; unsigned digits=0; dataFlash.budget=Frame;
	CHECK(output.get(vault,time,id,OathOutput::Display,{true,true},100,[](std::uint64_t,OathOutput,OathEvidence& e){ e={true,true,true,true,false}; return true; },[&](std::uint64_t,OathOutput){ return permit; },[](std::uint8_t,const std::uint8_t*,std::size_t,std::uint64_t,unsigned,std::uint32_t& out){ out=123456; return true; },code,digits) && code==123456 && digits==6);
	Pair::Payload current; CHECK(pair.load(current)==OwnerLogState::Ready); OathPairedTransitionImages<64,N> images{saved.owner.keys,current.data},nextImages{};
	RecoverySnapshot next=saved; ++next.binding.generation; SecretBuffer<32> oldKey,newKey,newToken,newRoot,newDek;
	CHECK(verifyManagerCredential(saved.owner.credential,2,changedPassword,15,&oldKey)==ManagerVerifyResult::Match);
	CHECK(createManagerCredential(next.owner.credential,3,ManagerKdfMin,password,15,[&](auto* out,std::size_t size){ return rng(out,size); },&newKey));
	const VaultDataBinding gb{vaultId,10,1},ob{vaultId,20,4}; VaultSnapshot<64,1> gf(gs); VaultSnapshot<N,4> of(os); const auto transform=[](auto&,const auto&,const auto&){ return true; };
	CHECK((prepareOathPairedRekeyImages(nextImages,newToken,images,saved.binding,gb,ob,oldKey,newKey,gf,of,registry,aead,rng,transform,allowed)));
	next.owner.keys=nextImages.slots; next.owner.attempts=next.owner.recoveryAttempts={3,1,8};
	OathPairedRekeyStore<64,N,Pair,decltype(allowed),decltype(factory)> rekey(pair,allowed,factory,8);
	CHECK(rekey.commitChange(saved,next,images.data,images.data,allowed)==C::Failed);
	// 構造と世代が正しくても、期待暗号文が異なる場合は両領域の確定を拒否する。
	{ auto stale=images.data; stale.back()^=1; CHECK(Codec::advancesBoth(stale,nextImages.data,vaultId));
		const auto oldAnchor=anchor.current; const auto oldOwner=ownerFlash.slots,oldData=dataFlash.slots;
		CHECK(rekey.commitChange(saved,next,stale,nextImages.data,allowed)==C::Conflict && anchor.current==oldAnchor && ownerFlash.slots==oldOwner && dataFlash.slots==oldData);
	}
	CHECK(rekey.commitChange(saved,next,images.data,nextImages.data,[](){ return false; })==C::Denied);
	ownerFlash.budget=Frame; dataFlash.budget=Frame-1; CHECK(rekey.commitChange(saved,next,images.data,nextImages.data,allowed)==C::Failed);
	Pair::Payload afterFailure; CHECK(pair.load(afterFailure)==OwnerLogState::Ready && afterFailure.owner==current.owner && afterFailure.data==current.data);
	ownerFlash.budget=dataFlash.budget=Frame; CHECK(rekey.commitChange(saved,next,images.data,nextImages.data,allowed)==C::Saved);
	CHECK(rekey.commitChange(saved,next,images.data,nextImages.data,allowed)==C::Conflict);
	CHECK(owner.loadRecovery(saved) && saved.binding.generation==3 && decodeVaultSlots(slots,saved.binding,saved.owner.keys.data(),saved.owner.keys.size()));
	CHECK(!unwrapVaultKey(recovered,slots.owner,saved.binding,oldKey,aead) && unwrapVaultKey(newRoot,slots.owner,saved.binding,newKey,aead) && mbedtls_ct_memcmp(root.data(),newRoot.data(),32)!=0);
	CHECK(deriveRecoveryWrappingKey(newToken,wrap) && unwrapVaultKey(recovered,slots.recovery,vault_recovery_detail::recoveryBinding(saved.binding),wrap,aead) && mbedtls_ct_memcmp(newRoot.data(),recovered.data(),32)==0);
	CHECK(!vault.verify() && key.derive(newDek,newRoot)); Vault rotated(oath,newDek,aead,rng,allowed,registry);
	CHECK(rotated.readBindings(map,generation) && generation==5 && map.lookup(0,3)==id);
	CHECK(rotated.withRecord(id,[](const std::uint8_t* data,std::size_t size,std::uint64_t g){ OathRecordView r; return g==5 && viewOathRecord(data,size,r,true) && r.counter==1; }));
	CHECK(!general.load(plain,generation,root,aead,allowed) && general.load(plain,generation,newRoot,aead,allowed) && generation==2);
}
int main(){ testRegistry(); testPair(); testEnrollment(); std::cout<<"OATH anchored registry PASS\n"; }
