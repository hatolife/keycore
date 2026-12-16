#include <manager_http_inventory.hpp>
#include "manager_inventory_rekey.hpp"
#include "manager_inventory_association.hpp"
#include "manager_cm_identity.hpp"
#include <keycore/manager_http_passkey_route.hpp>
#include "manager_inventory_export.hpp"
#include "manager_bound_metadata.hpp"
#include "manager_inventory_action_route.hpp"
#include "recovery_device_id_store.hpp"
#include <string>
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
#include <manager_vault_mbedtls.hpp>
#include <mbedtls/md.h>
#else
#include <openssl/evp.h>
#include <openssl/hmac.h>
#endif
#include <cstring>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
using Aead=VaultMbedTlsAead;
#else
class Aead {
	struct Context { EVP_CIPHER_CTX* ctx=EVP_CIPHER_CTX_new(); ~Context(){ EVP_CIPHER_CTX_free(ctx); } };
public:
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
#ifdef KEYCORE_VAULT_TEST_MBEDTLS
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); return md && mbedtls_md_hmac(md,key.data(),key.size(),p,n,out)==0; }
#else
	bool mac(const std::uint8_t* p,std::size_t n,std::uint8_t* out){ unsigned len=0; return HMAC(EVP_sha256(),key.data(),static_cast<int>(key.size()),p,n,out,&len) && len==32; }
#endif
};
struct Rng { unsigned next=1; bool operator()(std::uint8_t* p,std::size_t n){ for(std::size_t i=0;i<n;++i){ p[i]=static_cast<std::uint8_t>(next++); } return true; } };
constexpr std::size_t N=1024, Capacity=960, Page=256, Bytes=1280;
struct Flash {
	std::array<std::array<std::uint8_t,Bytes>,2> slots;
	std::size_t budget=Bytes; std::uint32_t* clock=nullptr; std::uint32_t advance=0;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){ if(slot>=2 || off>Bytes || n>Bytes-off || n!=Page || off%Page){ return false; } std::copy_n(slots[slot].data()+off,n,out); return true; }
	bool erase(unsigned slot){ if(slot>=2){ return false; } slots[slot].fill(0xff); return true; }
	bool program(unsigned slot,std::size_t off,const std::uint8_t* p,std::size_t n){
		if(slot>=2 || off>Bytes || n>Bytes-off || n!=Page || off%Page){ return false; }
		for(std::size_t i=0;i<n;++i){ if(!budget || (slots[slot][off+i]&p[i])!=p[i]){ return false; } --budget; slots[slot][off+i]&=p[i]; } if(clock){ *clock+=advance; } return true;
	}
};
struct Anchor {
	OwnerAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved; bool uncertainSaved=false; std::uint32_t* clock=nullptr; std::uint32_t advance=0;
	bool load(OwnerAnchor& out){ out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const OwnerAnchor& before,const OwnerAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		if(result==OwnerAnchorWrite::Saved || (result==OwnerAnchorWrite::Uncertain && uncertainSaved)){ current=after; if(clock){ *clock+=advance; } }
		return result;
	}
};
struct Virgin { bool& value; bool operator()(){ return value; } };
using Log=ManagerOwnerAnchoredLog<N+61,Page,Flash,Auth,Anchor>;
using Store=VaultAnchoredSnapshotStore<N,2,Page,Flash,Auth,Anchor,Virgin>;
using Inventory=VaultInventoryRecord<N,2,Capacity,1,Page,Flash,Auth,Anchor,Virgin>;
using W=OwnerLogWrite;
// 0032のpack / plan_bound_capture / plan_local_editで生成した架空データを用いる。
constexpr char beforeDoc[]=R"json({"version":1,"inventory":{"version":1,"items":[{"id":"11111111111111111111111111111111","kind":"fido2-discoverable","device":"local-1","service":"Example","rp_id":"example.invalid","account":"same","comment":"","source":"device","presence":"present","pin_configured":null,"recovery":"pending","times":{"created_at":null,"registered_at":null,"first_seen_at":{"value":"2026-12-03T00:00:00Z","precision":"second","source":"host","confidence":"estimated"},"last_verified_at":{"value":"2026-12-03T00:00:00Z","precision":"second","source":"host","confidence":"estimated"},"replaced_at":null,"deleted_at":null,"last_used_at":null}}]},"bindings":{"10a33f064024879885c4b08fb2763a8d375be251aaa5987d9e61cb80a3415dd2":"11111111111111111111111111111111"},"key_check":"ea7d1e56801c57f726901ad9818bfd706be4f6beb5a2536a33d1d0905805be57"})json";
constexpr char afterDoc[]=R"json({"version":1,"inventory":{"version":2,"items":[{"id":"11111111111111111111111111111111","kind":"fido2-discoverable","device":"local-1","service":"Example","rp_id":"example.invalid","account":"same","comment":"note <tag>","source":"device","presence":"present","pin_configured":null,"recovery":"pending","times":{"created_at":null,"registered_at":null,"first_seen_at":{"value":"2026-12-03T00:00:00Z","precision":"second","source":"host","confidence":"estimated"},"last_verified_at":{"value":"2026-12-03T00:00:00Z","precision":"second","source":"host","confidence":"estimated"},"replaced_at":null,"deleted_at":null,"last_used_at":null},"display_label":"work"}]},"bindings":{"10a33f064024879885c4b08fb2763a8d375be251aaa5987d9e61cb80a3415dd2":"11111111111111111111111111111111"},"key_check":"ea7d1e56801c57f726901ad9818bfd706be4f6beb5a2536a33d1d0905805be57"})json";
// 実台帳検証器を使用し、遷移拒否の試験だけ追加で注入する。
struct Validator : InventoryMetadataValidator {
	Validator():InventoryMetadataValidator("11111111111111111111111111111111"){}
	bool allowed=true;
	static bool equal(const std::uint8_t* p,std::size_t n,const char* text){ return n==std::strlen(text) && !std::memcmp(p,text,n); }
	bool transition(const std::uint8_t* a,std::size_t an,const std::uint8_t* b,std::size_t bn){ return allowed && InventoryMetadataValidator::transition(a,an,b,bn); }
};
template<std::size_t S> bool zero(const SecretBuffer<S>& b){ return std::all_of(b.data(),b.data()+S,[](std::uint8_t v){ return v==0; }); }
void testInventory(){
	static_assert(Log::recordBytes()==Bytes,"unexpected frame size");
	const std::array<VaultSnapshotSpec,2> specs{{{1,Capacity},{4,16}}}; std::array<std::uint8_t,16> vault; vault.fill(7);
	const std::uint8_t unrelated[]={4,5,6,7}; const Store::Records first{{{1,reinterpret_cast<const std::uint8_t*>(beforeDoc),sizeof(beforeDoc)-1},{4,unrelated,sizeof(unrelated)}}};
	SecretBuffer<32> dek,wrong; std::memset(dek.data(),0x11,32); std::memset(wrong.data(),0x33,32);
	SecretBuffer<Capacity> out,candidate; std::memcpy(candidate.data(),afterDoc,sizeof(afterDoc)-1);
	SecretBuffer<N> snapshot; Store::Records views{}; std::uint32_t generation=99; std::size_t size=99;
	Aead aead; Auth auth; auth.key.fill(0x42); Rng rng; Validator validator; Flash flash; Anchor anchor; bool virgin=true;
	Log log(flash,auth,anchor); Store store(log,{virgin},specs,vault,20); Inventory inventory(store);
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	CHECK(!inventory.load(out,size,generation,dek,aead,validator,yes) && !size && !generation && zero(out));
	CHECK(store.provision(dek,first,aead,rng,yes)==W::Saved); virgin=false;
	CHECK(inventory.load(out,size,generation,dek,aead,validator,yes) && generation==1 && Validator::equal(out.data(),size,beforeDoc));
	CHECK(!inventory.load(out,size,generation,wrong,aead,validator,yes) && !size && !generation && zero(out));
	CHECK(!inventory.load(out,size,generation,dek,aead,validator,no) && zero(out));
	const auto baseline=flash; const auto saved=anchor;
	CHECK(inventory.replace(2,candidate,sizeof(afterDoc)-1,dek,aead,rng,validator,yes)==W::Conflict);
	CHECK(inventory.replace(1,candidate,Capacity+1,dek,aead,rng,validator,yes)==W::Failed);
	CHECK(inventory.replace(1,candidate,sizeof(afterDoc)-1,dek,aead,rng,validator,no)==W::Denied);
	CHECK(inventory.replace(1,candidate,1,dek,aead,rng,validator,yes)==W::Failed);
	validator.allowed=false; CHECK(inventory.replace(1,candidate,sizeof(afterDoc)-1,dek,aead,rng,validator,yes)==W::Failed); validator.allowed=true;
	CHECK(flash.slots==baseline.slots && anchor.current==saved.current);
	for(std::size_t cut=0;cut<=Bytes;++cut){
		auto f=baseline; auto h=saved; f.budget=cut; Log writer(f,auth,h); Store s(writer,{virgin},specs,vault,20); Inventory i(s);
		const auto result=i.replace(1,candidate,sizeof(afterDoc)-1,dek,aead,rng,validator,yes);
		Log reboot(f,auth,h); Store restored(reboot,{virgin},specs,vault,20); Inventory recovered(restored);
		CHECK(recovered.load(out,size,generation,dek,aead,validator,yes));
		CHECK(generation==(cut==Bytes?2u:1u) && Validator::equal(out.data(),size,cut==Bytes?afterDoc:beforeDoc));
		CHECK(result==(cut==Bytes?W::Saved:W::Failed));
		CHECK(restored.load(snapshot,generation,dek,aead,yes) && restored.decode(views,snapshot) && views[1].size==sizeof(unrelated) && !std::memcmp(views[1].data,unrelated,sizeof(unrelated)));
	}
	for(bool committed:{false,true}){
		auto f=baseline; auto h=saved; f.budget=Bytes; h.result=OwnerAnchorWrite::Uncertain; h.uncertainSaved=committed;
		Log writer(f,auth,h); Store s(writer,{virgin},specs,vault,20); Inventory i(s);
		CHECK(i.replace(1,candidate,sizeof(afterDoc)-1,dek,aead,rng,validator,yes)==W::Uncertain);
		CHECK(!i.load(out,size,generation,dek,aead,validator,yes) && !size && !generation && zero(out));
		CHECK(i.replace(1,candidate,sizeof(afterDoc)-1,dek,aead,rng,validator,yes)==W::Uncertain);
		Log reboot(f,auth,h); Store restored(reboot,{virgin},specs,vault,20); Inventory recovered(restored);
		CHECK(recovered.load(out,size,generation,dek,aead,validator,yes) && generation==(committed?2u:1u));
	}
	flash.budget=Bytes; CHECK(inventory.replace(1,candidate,sizeof(afterDoc)-1,dek,aead,rng,validator,yes)==W::Saved);
	CHECK(inventory.load(out,size,generation,dek,aead,validator,yes) && generation==2 && Validator::equal(out.data(),size,afterDoc));
	CHECK(inventory.replace(1,candidate,sizeof(afterDoc)-1,dek,aead,rng,validator,yes)==W::Conflict);
	for(const auto& slot:flash.slots){ const char needle[]="note <tag>"; CHECK(std::search(slot.begin(),slot.end(),needle,needle+sizeof(needle)-1)==slot.end()); }
	flash.slots[1][50]^=1; CHECK(!inventory.load(out,size,generation,dek,aead,validator,yes) && !size && !generation && zero(out));
}
void testService(){
	using Service=ManagerVaultInventoryService<N,2,Capacity,1,Page,Flash,Auth,Anchor,Virgin>;
	const std::array<VaultSnapshotSpec,2> specs{{{1,Capacity},{4,16}}}; std::array<std::uint8_t,16> vault; vault.fill(7);
	const std::uint8_t unrelated[]={4,5,6,7}; const Store::Records first{{{1,reinterpret_cast<const std::uint8_t*>(beforeDoc),sizeof(beforeDoc)-1},{4,unrelated,sizeof(unrelated)}}};
	SecretBuffer<32> dek; std::memset(dek.data(),0x11,32);
	SecretBuffer<Capacity> out,candidate; std::memcpy(candidate.data(),afterDoc,sizeof(afterDoc)-1);
	std::uint32_t generation=99,t=0; std::size_t size=99;
	Aead aead; Auth auth; auth.key.fill(0x42); Rng rng; Validator validator; Flash flash; Anchor anchor; bool virgin=true;
	Log log(flash,auth,anchor); Store store(log,{virgin},specs,vault,20); Inventory inventory(store);
	auto yes=[](){ return true; }; auto now=[&](){ return t; };
	CHECK(store.provision(dek,first,aead,rng,yes)==W::Saved); virgin=false; flash.budget=Bytes;
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner); Service service(access,owner,coordinator,lifecycle,inventory);
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true};
	auto load=[&](){ return service.load(peer,out,size,generation,now,aead,validator); };
	std::array<char,33> id{}; id.fill('1'); id[32]=0;
	const std::uint8_t note[]="note <tag>",label[]="work";
	auto edit=[&](){ return service.editMetadata(peer,1,id,note,sizeof(note)-1,label,sizeof(label)-1,now,aead,rng); };
	auto login=[&](){ const auto id=owner.beginLogin(1,ManagerTransport::VerifiedHttps,t); CHECK(id && owner.complete(1,id,true,t)); };
	auto unlock=[&](){ CHECK(lifecycle.unlockManager(1,now,yes,[&](SecretBuffer<32>& key){ std::copy_n(dek.data(),32,key.data()); return true; })); };
	CHECK(!load() && zero(out) && edit()==W::Denied);
	CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation(); CHECK(!load() && edit()==W::Denied);
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); CHECK(!load() && edit()==W::Denied);
	login(); CHECK(!load() && edit()==W::Denied); unlock();
	peer.transport=ManagerTransport::Http; CHECK(!load() && edit()==W::Denied); peer.transport=ManagerTransport::VerifiedHttps;
	peer.usbManagement=false; CHECK(!load() && edit()==W::Denied); peer.usbManagement=true;
	peer.channel=2; CHECK(!load() && edit()==W::Denied); peer.channel=1;
	--peer.generation; CHECK(!load() && edit()==W::Denied); ++peer.generation;
	const auto fido=coordinator.beginFido(); CHECK(fido && !load() && edit()==W::Denied); CHECK(coordinator.finishFido(fido));
	CHECK(load() && generation==1 && Validator::equal(out.data(),size,beforeDoc));
	CHECK(service.readInventory(peer,out,size,generation,now,aead) && generation==1);
	const char forbidden[]="key_check"; CHECK(std::search(out.data(),out.data()+size,forbidden,forbidden+sizeof(forbidden)-1)==out.data()+size);
	const char forbidden2[]="bindings"; CHECK(std::search(out.data(),out.data()+size,forbidden2,forbidden2+sizeof(forbidden2)-1)==out.data()+size);
	// 次ページ前の期限切れでは旧世代を保持し、鍵解除をやり直す。
	flash.clock=&t; flash.advance=30000; CHECK(edit()==W::Denied); flash.clock=nullptr;
	CHECK(anchor.current.revision==1 && !load() && zero(out)); unlock(); CHECK(load() && generation==1);
	// コミット直後の失効では成功を公開しない。再認証・再読込みで新世代を確認する。
	flash.budget=Bytes; anchor.clock=&t; anchor.advance=30000; CHECK(edit()==W::Uncertain); anchor.clock=nullptr;
	CHECK(anchor.current.revision==2 && !load() && zero(out)); lifecycle.logout(); login(); unlock();
	CHECK(load() && generation==2 && Validator::equal(out.data(),size,afterDoc));
	CHECK(edit()==W::Conflict); lifecycle.logout(); CHECK(!load() && zero(out)); CHECK(!service.readInventory(peer,out,size,generation,now,aead) && zero(out));
}
void testRoute(){
	using Service=ManagerVaultInventoryService<N,2,Capacity,1,Page,Flash,Auth,Anchor,Virgin>; using S=ManagerHttpStatus;
	const std::array<VaultSnapshotSpec,2> specs{{{1,Capacity},{4,16}}}; std::array<std::uint8_t,16> vault; vault.fill(7);
	const Store::Records first{{{1,reinterpret_cast<const std::uint8_t*>(beforeDoc),sizeof(beforeDoc)-1},{4,nullptr,0}}};
	SecretBuffer<32> dek; std::memset(dek.data(),0x11,32); Aead aead; Auth auth; auth.key.fill(0x42); Rng rng; Flash flash; Anchor anchor; bool virgin=true;
	Log log(flash,auth,anchor); Store store(log,{virgin},specs,vault,20); Inventory inventory(store);
	std::uint32_t t=0; auto now=[&](){ return t; }; auto yes=[](){ return true; };
	CHECK(store.provision(dek,first,aead,rng,yes)==W::Saved); virgin=false; flash.budget=Bytes;
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner); Service service(access,owner,coordinator,lifecycle,inventory);
	ManagerInventoryHttpRoute<Capacity,Service,decltype(now),Aead,Rng> route(access,owner,lifecycle,service,now,aead,rng);
	CHECK(access.select(ManagerMode::Secure,true)); ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true,1};
	const auto login=owner.beginLogin(1,peer.transport,t); CHECK(login && owner.complete(1,login,true,t));
	auto unlock=[&](){ CHECK(lifecycle.unlockManager(1,now,yes,[&](SecretBuffer<32>& key){ std::copy_n(dek.data(),32,key.data()); return true; })); };
	std::array<std::uint8_t,Capacity+4> output{}; std::size_t written=0;
	const char csrf[]="11111111111111111111111111111111"; ManagerHttpPolicy policy{"keycore.invalid","https://keycore.invalid",csrf,2600};
	auto call=[&](const char* path,const std::string& body,std::size_t capacity=Capacity+4){
		const auto raw=std::string("POST ")+path+" HTTP/1.1\r\nHost: keycore.invalid\r\nOrigin: https://keycore.invalid\r\nContent-Type: application/octet-stream\r\nX-KeyCore-CSRF: "+csrf+"\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
		ManagerHttpRequest req{}; CHECK(ManagerHttp::parse(raw.data(),raw.size(),policy,req)==ManagerHttpResult::Ok);
		return route.dispatch(req,peer,t,output.data(),capacity,written);
	};
	const char* read="/api/v1/inventory-read"; const char* edit="/api/v1/inventory-metadata-edit";
	CHECK(call(read,"")==S::Denied); unlock(); CHECK(call(read,"",4)==S::Invalid); CHECK(call(read,"x")==S::Invalid);
	CHECK(call(read,"")==S::Ok && written>4 && output[0]==1 && route.permit(peer,t));
	const std::string publicDoc(reinterpret_cast<const char*>(output.data()+4),written-4); CHECK(publicDoc.find("bindings")==std::string::npos && publicDoc.find("key_check")==std::string::npos);
	auto other=peer; ++other.connection;
	CHECK(!route.permit(other,t) && !route.permit(peer,t));
	peer.connection=0; CHECK(call(read,"")==S::Denied && !written);
	peer.connection=3; CHECK(call(read,"")==S::Ok && route.permit(peer,t));
	unlock(); CHECK(!route.permit(peer,t)); CHECK(call(read,"")==S::Ok && route.permit(peer,t));
	std::string body(40,'\0'); body[0]=1; body.replace(4,32,32,'1'); body[36]=10; body[38]=4; body+="note <tag>work";
	for(std::size_t cut=0;cut<body.size();++cut){ CHECK(call(edit,body.substr(0,cut))==S::Invalid && !written); }
	auto bad=body; bad[4]='z'; CHECK(call(edit,bad)==S::Invalid); bad=body; bad[40]=0; CHECK(call(edit,bad)==S::Invalid);
	CHECK(call(edit,body)==S::Ok && !written && route.permit(peer,t)); CHECK(call(edit,body)==S::Conflict && !written);
	CHECK(call(read,"")==S::Ok && output[0]==2 && std::string(reinterpret_cast<const char*>(output.data()+4),written-4).find("note <tag>")!=std::string::npos);
	// 配送失敗後は同じ解除世代だけをロックし、確定済み編集は再実行しない。
	const ManagerHttpRoute routes[]={route.route()}; ManagerHttpRouter<1> router(access,routes);
	auto request=[&](const char* path,const std::string& data){ ++peer.connection; return router.dispatch({true,{path,std::strlen(path)},{data.data(),data.size()}},peer,t,output.data(),output.size(),written); };
	auto finish=[&](bool ok){ return router.responseComplete(peer.connection,ok,t); };
	CHECK(request(read,"")==S::Ok && output[0]==2 && router.permit(peer,t)); CHECK(!router.responseComplete(peer.connection-1,false,t) && finish(true));
	CHECK(request(read,"")==S::Ok && !finish(false) && !lifecycle.managerLease(peer.channel,t) && owner.authenticated(peer.channel,t));
	CHECK(request(read,"")==S::Denied); finish(true); unlock();
	CHECK(request(read,"")==S::Ok); const auto oldLease=lifecycle.managerLease(peer.channel,t); unlock(); const auto newLease=lifecycle.managerLease(peer.channel,t); CHECK(oldLease && newLease && oldLease!=newLease);
	CHECK(!router.permit(peer,t) && !finish(true) && lifecycle.managerLease(peer.channel,t)==newLease);
	body[0]=2; flash.budget=Bytes; CHECK(request(edit,body)==S::Ok && !finish(false) && !lifecycle.managerLease(peer.channel,t));
	unlock(); CHECK(request(edit,body)==S::Conflict); finish(true);
	CHECK(request(read,"")==S::Ok && output[0]==3 && finish(true));
	router.channelClosed(peer.channel,t); CHECK(!lifecycle.managerLease(peer.channel,t) && !owner.authenticated(peer.channel,t));
	lifecycle.logout(); CHECK(!route.permit(peer,t) && call(read,"")==S::Denied); CHECK(call("/api/v1/other","")==S::NotFound);
}
void testKeyGuard(){
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint32_t t=0; auto now=[&](){ return t; }; auto yes=[](){ return true; };
	CHECK(access.select(ManagerMode::Secure,true)); const auto login=owner.beginLogin(1,ManagerTransport::VerifiedHttps,t); CHECK(login && owner.complete(1,login,true,t));
	CHECK(lifecycle.unlockManager(1,now,yes,[](SecretBuffer<32>& key){ std::memset(key.data(),0x11,32); return true; }));
	t=299999; CHECK(owner.admit(1,ManagerOperation::ReadPasskeys,0,false,t));
	CHECK(!lifecycle.withManagerKeyGuarded(1,now,yes,[&](const SecretBuffer<32>& key,auto guard){ CHECK(guard() && key.data()[0]==0x11); ++t; CHECK(!guard() && zero(key)); return false; }));
	CHECK(owner.authenticated(1,t));
	CHECK(!lifecycle.withManagerKeyGuarded(1,now,yes,[](const SecretBuffer<32>&,auto){ CHECK(false); return true; }));
}
// ペア保存のアダプターを介しても台帳サービスの権限・遷移・非公開フィールドを維持する。
struct PairAnchor {
	ManagerPairAnchor current{}; OwnerAnchorWrite result=OwnerAnchorWrite::Saved;
	bool load(ManagerPairAnchor& out){ out=current; return true; }
	template<class Guard> OwnerAnchorWrite replace(const ManagerPairAnchor& before,const ManagerPairAnchor& after,Guard guard){
		if(!(before==current)){ return OwnerAnchorWrite::Conflict; }
		if(!guard()){ return OwnerAnchorWrite::Denied; }
		if(result==OwnerAnchorWrite::Saved){ current=after; } return result;
	}
};
void testPairedService(){
	using Pair=ManagerPairedLog<252,N+61,Page,Flash,Auth,Flash,Auth,PairAnchor>;
	using PairedStore=VaultPairedSnapshotStore<N,2,Pair,Virgin>;
	using PairedRecord=VaultPairedInventoryRecord<N,2,Capacity,1,Pair,Virgin>;
	using Service=ManagerPairedVaultInventoryService<N,2,Capacity,1,Pair,Virgin>;
	const std::array<VaultSnapshotSpec,2> specs{{{1,Capacity},{4,16}}}; std::array<std::uint8_t,16> vault; vault.fill(7);
	const std::uint8_t unrelated[]={4,5,6,7}; const PairedStore::Records first{{{1,reinterpret_cast<const std::uint8_t*>(beforeDoc),sizeof(beforeDoc)-1},{4,unrelated,sizeof(unrelated)}}};
	SecretBuffer<32> dek; std::memset(dek.data(),0x11,32); SecretBuffer<N> snapshot; VaultSnapshot<N,2> format(specs); VaultDataImage<N> image;
	Aead aead; Rng rng; CHECK(format.encode(snapshot,first) && sealVaultData(image,VaultDataBinding{vault,20,1},dek,snapshot,aead,rng)); snapshot.clear();
	Flash of,df; Auth oa,da; oa.key.fill(0x12); da.key.fill(0x34); PairAnchor anchor; Pair pair(of,oa,df,da,anchor);
	// この試験では所有者画像の意味検証は行わない。実認証・資格情報保存との結合はmanager_paired_enrollment.cppで検証する。
	Pair::Payload initial; initial.owner.fill(5); initial.data=image.bytes; auto yes=[](){ return true; }; CHECK(pair.append(nullptr,initial,yes)==W::Saved);
	const auto ownerBefore=of.slots; const auto ownerAnchor=anchor.current.owner;
	bool virgin=false; ManagerPairedDataView<Pair> view(pair); PairedStore store(view,{virgin},specs,vault,20); PairedRecord record(store);
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner); Service service(access,owner,coordinator,lifecycle,record);
	std::uint32_t t=0,generation=0; std::size_t size=0; SecretBuffer<Capacity> out; auto now=[&](){ return t; };
	CHECK(access.select(ManagerMode::Secure,true)); ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true};
	std::array<char,33> id{}; id.fill('1'); id[32]=0; const std::uint8_t note[]="note <tag>",label[]="work";
	auto edit=[&](std::uint32_t expected){ return service.editMetadata(peer,expected,id,note,sizeof(note)-1,label,sizeof(label)-1,now,aead,rng); };
	auto read=[&](){ return service.readInventory(peer,out,size,generation,now,aead); };
	CHECK(!read() && edit(1)==W::Denied); const auto login=owner.beginLogin(1,ManagerTransport::VerifiedHttps,t); CHECK(login && owner.complete(1,login,true,t));
	CHECK(!read() && edit(1)==W::Denied); CHECK(lifecycle.unlockManager(1,now,yes,[&](SecretBuffer<32>& key){ std::copy_n(dek.data(),32,key.data()); return true; }));
	CHECK(read() && generation==1); const std::string before(reinterpret_cast<const char*>(out.data()),size); CHECK(before.find("key_check")==std::string::npos && before.find("bindings")==std::string::npos);
	df.budget=Bytes; CHECK(edit(1)==W::Saved && read() && generation==2 && edit(1)==W::Conflict);
	const std::string after(reinterpret_cast<const char*>(out.data()),size); CHECK(after.find("note <tag>")!=std::string::npos && after.find("key_check")==std::string::npos && after.find("bindings")==std::string::npos);
	CHECK(of.slots==ownerBefore && anchor.current.owner==ownerAnchor && anchor.current.data.revision==2);
	PairedStore::Records views{}; CHECK(store.load(snapshot,generation,dek,aead,yes) && store.decode(views,snapshot) && views[1].size==sizeof(unrelated) && !std::memcmp(views[1].data,unrelated,sizeof(unrelated)));
	df.budget=Bytes; anchor.result=OwnerAnchorWrite::Uncertain; CHECK(edit(2)==W::Uncertain && !read() && zero(out));
	ManagerPairedOwnerView<Pair> ownerView(pair); decltype(initial.owner) ownerImage{}; CHECK(ownerView.load(ownerImage)==OwnerLogState::Fault && of.slots==ownerBefore);
}
// DEK交換時には照合表だけを切り離し、台帳本体と非依存レコードを維持する。
namespace {
ManagerPasskeyText associationText(const char* s){
	ManagerPasskeyText value{}; value.size=static_cast<std::uint16_t>(std::strlen(s));
	std::memcpy(value.data,s,value.size); return value;
}
struct AssociationProvider {
	bool allowSyntheticRemoval=false;
	template<class Verify> bool erase(std::uint64_t grant,std::uint64_t revision,std::uint32_t index,Verify verify){
		CHECK(allowSyntheticRemoval);
		if(catalog.existing!=1 || !grant || grant!=active || revision!=catalog.revision || index ||
			!withRecord(grant,index,verify) || grant!=active || revision!=catalog.revision){ return false; }
		allowSyntheticRemoval=false; catalog={revision+1,0,8}; return true;
	}
	bool repeat=false,changed=false,mismatch=false,expire=false;
	std::uint64_t active=0;
	ManagerPasskeyInfo catalog{9,1,7};
	std::uint64_t grant() const{ return active; }
	void invalidate(){ active=0; }
	bool authenticate(const std::uint8_t*,std::size_t){ active=7; return true; }
	bool info(std::uint64_t g,ManagerPasskeyInfo& out){ out=catalog; return g && g==active; }
	template<class Use> bool withRecord(std::uint64_t g,std::uint32_t index,Use use){
		if(!g || g!=active || index){ return false; }
		const std::uint8_t credential[]="credential",user[]="user";
		ManagerCmRecord row; row.display.rp=associationText("example.invalid"); row.display.service=associationText("Example");
		row.display.account=associationText(mismatch?"other":"same"); row.credential=credential; row.credentialSize=sizeof(credential)-1;
		row.user=user; row.userSize=sizeof(user)-1;
		const bool result=use(row);
		if(repeat){ use(row); }
		if(changed){ ++catalog.revision; }
		if(expire){ invalidate(); }
		return result;
	}
};
using AssociationDevice=RecoveryDeviceIdAnchoredStore<Page,Flash,Auth,Anchor,Virgin>;
}
void testAssociation(bool emit=false,bool interactive=false,bool importing=false,bool actions=false){
	using Service=ManagerRecoveryAssociation<Capacity,Inventory,AssociationProvider,AssociationDevice>;
	const std::array<VaultSnapshotSpec,2> specs{{{1,Capacity},{4,16}}}; std::array<std::uint8_t,16> vault; vault.fill(7);
	std::array<std::uint8_t,32> device; device.fill('d');
	std::string bound=beforeDoc;
	bound.replace(bound.find("ea7d1e56801c57f726901ad9818bfd706be4f6beb5a2536a33d1d0905805be57"),64,"862bc8483e4fbb3e880afc2d7d95a58b6b3114aea7150439b15eb8ffaf2c9409");
	bound.replace(bound.find("10a33f064024879885c4b08fb2763a8d375be251aaa5987d9e61cb80a3415dd2"),64,"7a19fd8cb21fa2c38bd9bf61dc2b99b1abb07d237f829213adf91710a76a22cb");
	if(importing){ bound=R"json({"version":1,"inventory":{"version":1,"items":[]},"bindings":{},"key_check":null})json"; }
	const std::uint8_t unrelated[]={4,5,6,7}; const Store::Records first{{{1,reinterpret_cast<const std::uint8_t*>(bound.data()),bound.size()},{4,unrelated,sizeof(unrelated)}}};
	SecretBuffer<32> dek; std::memset(dek.data(),0x11,32);
	Aead aead; Auth auth; auth.key.fill(0x42); Rng rng; Flash flash; Anchor anchor; bool virgin=true;
	Log log(flash,auth,anchor); Store store(log,{virgin},specs,vault,20); Inventory inventory(store);
	auto yes=[](){ return true; }; std::uint32_t t=0; auto now=[&](){ return t; };
	CHECK(store.provision(dek,first,aead,rng,yes)==W::Saved); virgin=false; flash.budget=Bytes;
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerSecretLifecycle lifecycle(access,owner);
	AssociationProvider provider; Flash idFlash; Anchor idAnchor; Auth idAuth; idAuth.key.fill(0x33); bool idVirgin=true;
	ManagerOwnerAnchoredLog<20,Page,Flash,Auth,Anchor> idLog(idFlash,idAuth,idAnchor);
	AssociationDevice recovery(idLog,{idVirgin});
	ManagerCmSession<AssociationProvider> cm(access,owner,coordinator,provider);
	Service service(access,owner,coordinator,lifecycle,cm,provider,inventory,recovery,vault,device,associationText("local-1"));
	CHECK(access.select(ManagerMode::Secure,true));
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true,88};
	const auto login=owner.beginLogin(1,peer.transport,t); CHECK(login && owner.complete(1,login,true,t));
	auto unlock=[&](){ CHECK(lifecycle.unlockManager(1,now,yes,[&](SecretBuffer<32>& k){ std::copy_n(dek.data(),32,k.data()); return true; })); };
	unlock(); std::array<char,33> id{}; id.fill('1'); id[32]=0;
	std::uint32_t expected=1; bool connected=true;
	auto reserve=[&](){ return service.prepare(peer,expected,id,provider.catalog,0,true,t); };
	auto commit=[&](){ return service.commit(peer,now,[&](ManagerHttpPeer p){ return connected && p.connection==88; },aead,rng); };
	CHECK(!reserve().target);
	const std::uint8_t pin[]={1};
	auto grant=[&](){ CHECK(cm.authenticate(peer,pin,1,now)); };
	grant(); CHECK(!service.prepare(peer,1,id,provider.catalog,0,false,t).target);
	peer.connection=0; CHECK(!reserve().target); peer.connection=88;
	peer.usbManagement=false; CHECK(!reserve().target); peer.usbManagement=true;
	ManagerOwnerSession alternate(access); ManagerSecretLifecycle wrong(access,alternate);
	Service mixed(access,owner,coordinator,wrong,cm,provider,inventory,recovery,vault,device,associationText("local-1"));
	CHECK(!mixed.prepare(peer,1,id,provider.catalog,0,true,t).target);
	std::uint64_t event=0;
	auto approve=[&](bool authOk=true,bool physical=true){
		if(!lifecycle.managerLease(1,t)){ unlock(); }
		const auto target=reserve(); CHECK(target.target && !reserve().target);
		if(authOk){
			const auto a=owner.beginReauth(1,ManagerOperation::AssociateRecoveryDevice,target.target,t);
			CHECK(a && owner.complete(1,a,true,t));
		}
		if(physical){ CHECK(coordinator.physicalFor(target,++event,t)); }
	};
	approve(false); CHECK(commit()==W::Denied);
	approve(true,false); CHECK(commit()==W::Denied);
	approve(); CHECK(commit()==W::Denied);
	RecoveryDeviceId local;
	auto sample=[](std::uint8_t* data,std::size_t n){ for(std::size_t i=0;i<n;++i){ data[i]=static_cast<std::uint8_t>(17*i); } return true; };
	CHECK(initializeRecoveryDeviceId(local,recovery,sample,yes) && idAnchor.current.revision==1); idVirgin=false;
	if(importing){
		if(!lifecycle.managerLease(1,t)){ unlock(); }
		ManagerCmIdentity digest;
		using Backend=ManagerCmBackend<AssociationProvider,decltype(now),ManagerCmIdentity>;
		Backend backend(cm,provider,now,digest); ManagerPasskeys<Backend> passkeys(access,owner,coordinator,backend);
		ManagerPasskeyHttpRoute<Backend,decltype(cm)> route(access,owner,passkeys,cm);
		if(actions){
			using S=ManagerHttpStatus;
			auto live=[&](ManagerHttpPeer p){ return connected && p.channel==1 && p.connection>0; };
			using Bound=ManagerBoundMetadata<Capacity,Inventory,AssociationProvider,AssociationDevice,decltype(live)>;
			Bound metadata(access,owner,coordinator,lifecycle,cm,provider,inventory,recovery,live,vault,device,associationText("local-1"));
			ManagerInventoryHttpRoute<Capacity,Bound,decltype(now),Aead,Rng> editor(access,owner,lifecycle,metadata,now,aead,rng);
			ManagerInventoryActionRoute<Service,Bound,decltype(route),decltype(now),Aead,Rng> action(service,metadata,route,now,aead,rng);
			const ManagerHttpRoute routes[]={route.route(),editor.route(),action.route()}; ManagerHttpRouter<3> router(access,routes);
			std::array<std::uint8_t,1032> response{}; std::size_t written=0;
			auto send=[&](const char* path,const std::string& data,bool deliver=true){
				response.fill(0); written=0; ++peer.connection; flash.budget=Bytes;
				const auto result=router.dispatch({true,{path,std::strlen(path)},{data.data(),data.size()}},peer,t,response.data(),response.size(),written);
				if(result==S::Ok){ CHECK(router.permit(peer,t)); }
				const auto ok=router.responseComplete(peer.connection,deliver,t);
				if(result==S::Ok){ CHECK(ok==deliver); }
				return result;
			};
			auto body=[&](){ return std::string(reinterpret_cast<const char*>(response.data()),written); };
			auto authenticate=[&](const std::string& proof){
				CHECK(proof.size()==4);
				std::uint32_t attempt=0; for(unsigned i=0;i<4;++i){ attempt|=std::uint32_t(static_cast<unsigned char>(proof[i]))<<(8*i); }
				const auto lock=coordinator.beginAuthentication(peer.channel,peer.transport,attempt,t);
				CHECK(lock && owner.complete(1,attempt,true,t) && coordinator.finishAuthentication(lock,true));
			};
			auto touch=[&](){ const auto active=coordinator.physicalTarget(t); CHECK(active.target && coordinator.physicalFor(active,++event,t)); };
			if(interactive){
				// 試験専用の独立した本体操作。HTTPで物理承認やプロバイダーの状態を変更しない。
				provider.allowSyntheticRemoval=true;
				std::string line;
				while(std::getline(std::cin,line)){
					if(line=="end"){ CHECK(!coordinator.physicalTarget(t).target && anchor.current.revision==4); return; }
					if(line=="touch"){ touch(); continue; }
					if(line=="found"){ CHECK(!provider.allowSyntheticRemoval && provider.catalog.existing==0 && anchor.current.revision==3); provider.catalog={11,1,7}; continue; }
					const auto space=line.find(' '); CHECK(space<58 && line.size()<=64);
					const auto path=line.substr(0,space); const auto n=std::stoul(line.substr(space+1)); CHECK(n<=63);
					std::string data(n,0); if(n){ CHECK(std::cin.read(&data[0],n)); }
					if(path=="/api/v1/owner-authenticate"){
						authenticate(data); std::cout<<"0\n"<<std::flush; continue;
					}
					if(path=="/api/v1/passkeys-cm-authenticate"){ CHECK(data.size()==1 && data[0]==1); }
					const auto status=send(path.c_str(),data);
					if(status!=S::Ok){ std::cout<<"-1\n"<<std::flush; continue; }
					std::cout<<written<<'\n'; if(written){ std::cout.write(reinterpret_cast<const char*>(response.data()),written); }
					std::cout.flush();
				}
				CHECK(false);
			}
			const auto read="/api/v1/inventory-read",prepare="/api/v1/inventory-import-prepare",begin="/api/v1/inventory-action-auth-begin";
			const auto save="/api/v1/inventory-action-commit",cancel="/api/v1/inventory-action-cancel";
			auto select=[&](){
				if(!lifecycle.managerLease(1,t)){ unlock(); }
				CHECK(send("/api/v1/passkeys-open","")==S::Ok && written==16);
				const auto row=body().substr(0,8)+std::string(4,0);
				CHECK(send("/api/v1/passkeys-read",row)==S::Ok && written>8);
				CHECK(send(read,"")==S::Ok && written>4);
				return body().substr(0,4)+row+char(1);
			};
			auto query=select(); const auto valid=query;
			CHECK(send(prepare,query+"!")==S::Invalid);
			query.back()=0; CHECK(send(prepare,query)==S::Invalid);
			query=valid; ++query[0]; CHECK(send(prepare,query)==S::Denied);
			CHECK(send(prepare,valid,false)==S::Ok && !coordinator.physicalTarget(t).target);
			CHECK(send(prepare,valid)==S::Denied);
			auto reserveRow=[&](){
				const auto q=select();
				CHECK(send(prepare,q)==S::Ok && written==8);
				const auto target=body(); CHECK(send(prepare,q)==S::Busy);
				return target;
			};
			auto target=reserveRow();
			auto otherTarget=target; otherTarget[0]^=1;
			CHECK(send(begin,otherTarget)==S::Denied);
			CHECK(send(cancel,target)==S::Ok && send(save,target)==S::Denied);
			target=reserveRow(); CHECK(send(begin,target,false)==S::Ok && !coordinator.physicalTarget(t).target);
			target=reserveRow(); CHECK(send(begin,target)==S::Ok); authenticate(body());
			CHECK(send(save,target)==S::Denied && anchor.current.revision==1);
			target=reserveRow(); CHECK(send(begin,target)==S::Ok); authenticate(body()); touch();
			provider.mismatch=true;
			CHECK(send(save,target)==S::Denied && anchor.current.revision==1); provider.mismatch=false;
			target=reserveRow(); CHECK(send(begin,target)==S::Ok); authenticate(body());
			lifecycle.lockManager(); CHECK(send(save,target)==S::Denied && !coordinator.physicalTarget(t).target);
			target=reserveRow(); t+=30001;
			CHECK(send(begin,target)==S::Denied && !coordinator.physicalTarget(t).target && anchor.current.revision==1);
			target=reserveRow(); CHECK(send(begin,target)==S::Ok); authenticate(body()); touch();
			CHECK(send(save,target)==S::Ok && written==0 && anchor.current.revision==2);
			CHECK(send(save,target)==S::Denied);
			CHECK(send(read,"")==S::Ok && body().find("example.invalid")!=std::string::npos && body().find("device_ids")==std::string::npos);
			const auto start=body().find("\"id\":\""); CHECK(start!=std::string::npos);
			const auto item=body().substr(start+6,32);
			provider.catalog={10,0,8};
			auto check=[&](){
				CHECK(send(read,"")==S::Ok);
				const auto request=body().substr(0,4)+item+char(1);
				CHECK(send("/api/v1/inventory-recheck-prepare",request)==S::Ok);
				const auto token=body(); CHECK(send(begin,token)==S::Ok); authenticate(body()); touch();
				CHECK(send(save,token)==S::Ok && send(read,"")==S::Ok);
				return body();
			};
			CHECK(check().find("\"unknown\"")!=std::string::npos && anchor.current.revision==3);
			provider.catalog={11,1,7};
			CHECK(check().find("\"present\"")!=std::string::npos && anchor.current.revision==4);
			const auto current=body().substr(0,4)+item+char(1);
			CHECK(send("/api/v1/inventory-recheck-prepare",current)==S::Ok);
			target=body(); CHECK(send(begin,target)==S::Ok);
			router.channelClosed(peer.channel,t);
			CHECK(!coordinator.physicalTarget(t).target && send(save,target)==S::Denied && anchor.current.revision==4);
			return;
		}
		std::uint8_t out[1032]{}; std::size_t size=0; char row[12]{};
		auto call=[&](const char* path,const char* data,std::size_t n){
			CHECK(route.dispatch({true,{path,std::strlen(path)},{data,n}},peer,t,out,sizeof(out),size)==ManagerHttpStatus::Ok);
			CHECK(route.permit(peer,t)); route.responseComplete(peer.connection,true,t);
		};
		call("/api/v1/passkeys-open",nullptr,0); CHECK(size==16);
		std::uint64_t view=0; std::memcpy(row,out,8);
		for(unsigned i=0;i<8;++i){ view|=std::uint64_t(out[i])<<(8*i); }
		auto zero=[](std::uint8_t*,std::size_t){ return false; };
		auto newId=[](std::uint8_t* data,std::size_t n){ for(std::size_t i=0;i<n;++i){ data[i]=static_cast<std::uint8_t>(i+1); } return true; };
		auto prepare=[&](bool confirm=true){ return service.prepareImport(route,peer,expected,view,0,confirm,now,newId); };
		CHECK(!prepare().target);
		call("/api/v1/passkeys-read",row,sizeof(row));
		CHECK(!prepare(false).target && !service.prepareImport(route,peer,expected,view,0,true,now,zero).target);
		const auto canceled=prepare(); CHECK(canceled.target); service.channelClosed(1);
		CHECK(!coordinator.reservationValid(canceled,t) && commit()==W::Denied);
		const auto revoked=prepare(); CHECK(revoked.target); lifecycle.lockManager(); service.poll(t);
		CHECK(!coordinator.reservationValid(revoked,t) && commit()==W::Denied);
		auto permitImport=[&](bool physical=true){
			if(!lifecycle.managerLease(1,t)){ unlock(); }
			const auto target=prepare(); CHECK(target.target && target.kind==ManagerWriteKind::ImportPasskeyMetadata);
			CHECK(!prepare().target);
			const auto challenge=owner.beginReauth(1,ManagerOperation::ImportPasskeyMetadata,target.target,t);
			CHECK(challenge && owner.complete(1,challenge,true,t));
			if(physical){ CHECK(coordinator.physicalFor(target,++event,t)); }
		};
		permitImport(false); CHECK(commit()==W::Denied);
		permitImport(); provider.mismatch=true; CHECK(commit()==W::Denied); provider.mismatch=false;
		permitImport(); provider.repeat=true; CHECK(commit()==W::Denied); provider.repeat=false;
		permitImport(); ++provider.catalog.revision; CHECK(commit()==W::Denied); --provider.catalog.revision;
		CHECK(anchor.current.revision==1);
		permitImport(); CHECK(commit()==W::Saved && anchor.current.revision==2 && commit()==W::Denied);
		SecretBuffer<Capacity> data; std::size_t n=0; std::uint32_t gen=0; InventoryMetadataValidator validator(nullptr,true);
		CHECK(inventory.load(data,n,gen,dek,aead,validator,yes) && gen==2);
		const std::string text(reinterpret_cast<const char*>(data.data()),n);
		CHECK(text.find("\"rp_id\":\"example.invalid\"")!=std::string::npos && text.find("\"account\":\"same\"")!=std::string::npos);
		CHECK(text.find("\"created_at\":null")!=std::string::npos && text.find("\"registered_at\":null")!=std::string::npos);
		CHECK(text.find("credential")==std::string::npos && text.find("\"user\"")==std::string::npos);
		expected=2; permitImport(); CHECK(commit()==W::Denied && anchor.current.revision==2);
		std::memcpy(id.data(),"0102030405060708090a0b0c0d0e0f10",32);
		auto recheck=[&](){
			if(!lifecycle.managerLease(1,t)){ unlock(); }
			CHECK(!service.prepareRecheck(peer,expected,id,false,now).target);
			const auto target=service.prepareRecheck(peer,expected,id,true,now); CHECK(target.target);
			const auto challenge=owner.beginReauth(1,ManagerOperation::RecheckPasskeyMetadata,target.target,t);
			CHECK(challenge && owner.complete(1,challenge,true,t) && coordinator.physicalFor(target,++event,t));
			flash.budget=Bytes; return commit();
		};
		CHECK(recheck()==W::Denied && anchor.current.revision==2);
		provider.catalog={10,2,6}; CHECK(recheck()==W::Denied && anchor.current.revision==2); // 2行目の取得失敗
		provider.catalog={11,0,8}; CHECK(recheck()==W::Saved && anchor.current.revision==3);
		CHECK(inventory.load(data,n,gen,dek,aead,validator,yes) && gen==3);
		auto missing=text; missing.replace(missing.find("\"present\""),9,"\"unknown\"");
		CHECK(std::string(reinterpret_cast<const char*>(data.data()),n)==missing);
		expected=3; provider.catalog={12,1,7}; CHECK(recheck()==W::Saved && anchor.current.revision==4);
		CHECK(inventory.load(data,n,gen,dek,aead,validator,yes) && gen==4 && std::string(reinterpret_cast<const char*>(data.data()),n)==text);
		return;
	}
	approve(); connected=false; CHECK(commit()==W::Denied); connected=true;
	approve(); peer.channel=2; CHECK(commit()==W::Denied); peer.channel=1;
	approve(); peer.connection=0; CHECK(commit()==W::Denied); peer.connection=88;
	approve(); service.cancel(); CHECK(commit()==W::Denied);
	approve(); unlock(); CHECK(commit()==W::Denied);
	approve(); provider.changed=true; CHECK(commit()==W::Denied); provider.changed=false;
	approve(); provider.repeat=true; CHECK(commit()==W::Denied); provider.repeat=false;
	approve(); provider.mismatch=true; CHECK(commit()==W::Denied); provider.mismatch=false;
	approve(); provider.expire=true; CHECK(commit()==W::Denied); provider.expire=false;
	grant(); expected=2; approve(); CHECK(commit()==W::Conflict); expected=1;
	id[1]='2'; approve(); CHECK(commit()==W::Denied); id[1]='1';
	CHECK(anchor.current.revision==1);
	approve(); peer.connection=89; CHECK(service.commit(peer,now,[](ManagerHttpPeer p){ return p.connection==89; },aead,rng)==W::Saved); peer.connection=88; CHECK(commit()==W::Denied);
	CHECK(anchor.current.revision==2);
	SecretBuffer<Capacity> loaded,detached; std::size_t n=0,size=0; std::uint32_t revision=0;
	InventoryMetadataValidator legacy(nullptr),validator(nullptr,true);
	CHECK(!inventory.load(loaded,n,revision,dek,aead,legacy,yes));
	CHECK(inventory.load(loaded,n,revision,dek,aead,validator,yes) && revision==2);
	const std::string result(reinterpret_cast<const char*>(loaded.data()),n);
	CHECK(result.find("\"device_ids\":{\"11111111111111111111111111111111\":\"kc1-00112233445566778899aabbccddeeff\"}")!=std::string::npos);
	CHECK(result.find("\"display_label\":\"\"")!=std::string::npos);
	expected=2; approve(); CHECK(commit()==W::Denied);
	CHECK(!prepareInventoryRekeyDocument(detached,size,loaded.data(),n,dek,vault,true));
	CHECK(!inventory_rekey_detail::prepare<true>(detached,size,loaded.data(),n,dek,vault,false));
	SecretBuffer<32> wrongKey; CHECK(!inventory_rekey_detail::prepare<true>(detached,size,loaded.data(),n,wrongKey,vault,true));
	CHECK(inventory_rekey_detail::prepare<true>(detached,size,loaded.data(),n,dek,vault,true));
	const std::string copy(reinterpret_cast<const char*>(detached.data()),size);
	CHECK(copy.find("kc1-00112233445566778899aabbccddeeff")!=std::string::npos && copy.find("\"bindings\":{},\"key_check\":null")!=std::string::npos);
	SecretBuffer<N> plain; std::uint32_t generation=0; Store::Records records{};
	CHECK(store.load(plain,generation,dek,aead,yes) && store.decode(records,plain) && generation==2);
	CHECK(records[1].size==sizeof(unrelated) && !std::memcmp(records[1].data,unrelated,sizeof(unrelated)));
	const std::array<std::uint32_t,1> independent{{4}};
	VaultInventoryRekeyPolicy<N,2,Capacity,1> deny(specs,independent,vault,true);
	VaultInventoryRekeyPolicy<N,2,Capacity,1,true> allow(specs,independent,vault,true);
	CHECK(!deny(plain,dek,wrongKey) && allow(plain,dek,wrongKey) && store.decode(records,plain));
	CHECK(records[0].size==size && !std::memcmp(records[0].data,detached.data(),size));
	CHECK(records[1].size==sizeof(unrelated) && !std::memcmp(records[1].data,unrelated,sizeof(unrelated)));
	RecoveryInventoryExport<Capacity,Inventory> exporter(access,owner,coordinator,lifecycle,inventory);
	auto prepare=[&](std::uint32_t rev,bool fresh=true){
		if(!lifecycle.managerLease(1,t)){ unlock(); }
		const auto target=exporter.prepare(peer,rev,t); CHECK(target.target && !exporter.prepare(peer,rev,t).target);
		if(fresh){ const auto attempt=coordinator.beginReauth(target,t); CHECK(attempt && owner.complete(1,attempt,true,t)); }
	};
	std::string section; unsigned count=0;
	auto seal=[&](bool interrupt=false){
		return exporter.seal(peer,now,[&](ManagerHttpPeer p){ return p.connection==88 && connected; },aead,
			[&](const SecretBuffer<Capacity>& input,std::size_t length,auto guard){
				CHECK(guard()); ++count;
				for(auto k=length;k<input.size();++k){ CHECK(!input.data()[k]); }
				section.assign(reinterpret_cast<const char*>(input.data()),length);
				if(interrupt){ connected=false; }
				return true;
			});
	};
	prepare(2,false); CHECK(!seal()); prepare(1); CHECK(!seal());
	prepare(2); peer.channel=2; CHECK(!seal()); peer.channel=1;
	prepare(2); unlock(); CHECK(!seal() && !count);
	prepare(2); CHECK(!seal(true) && count==1); connected=true; section.clear();
	prepare(2); CHECK(seal() && count==2 && !seal());
	CHECK(section.find("\"key_check\"")==std::string::npos && section.find("\"bindings\"")==std::string::npos);
	CHECK(section.find("\"device_ids\"")!=std::string::npos && section.find("kc1-00112233445566778899aabbccddeeff")!=std::string::npos);
	CHECK(anchor.current.revision==2 && idAnchor.current.revision==1);
	// 固定の架空データだけをNode試験の非公開パイプに返す。
	if(emit){ std::cout<<section; return; }
	auto alive=[&](ManagerHttpPeer p){ return connected && p.channel==1 && p.connection>0; };
	using Bound=ManagerBoundMetadata<Capacity,Inventory,AssociationProvider,AssociationDevice,decltype(alive)>;
	using S=ManagerHttpStatus;
	Bound editor(access,owner,coordinator,lifecycle,cm,provider,inventory,recovery,alive,vault,device,associationText("renamed"));
	ManagerInventoryHttpRoute<Capacity,Bound,decltype(now),Aead,Rng> route(access,owner,lifecycle,editor,now,aead,rng);
	const ManagerHttpRoute routes[]={route.route()}; ManagerHttpRouter<1> router(access,routes);
	std::array<std::uint8_t,Capacity+4> output{}; std::size_t written=0; flash.budget=Bytes;
	auto dispatch=[&](bool edit,const std::string& data){
		const auto path=edit?"/api/v1/inventory-metadata-edit":"/api/v1/inventory-read";
		++peer.connection; written=0; output.fill(0);
		return router.dispatch({true,{path,std::strlen(path)},{data.data(),data.size()}},peer,t,output.data(),output.size(),written);
	};
	auto finish=[&](bool ok){ return router.responseComplete(peer.connection,ok,t); };
	auto request=[&](bool edit,const std::string& data){
		const auto status=dispatch(edit,data);
		if(status==S::Ok){ CHECK(router.permit(peer,t) && finish(true)); }else{ finish(true); }
		return status;
	};
	auto read=[&](){
		if(!lifecycle.managerLease(1,t)){ unlock(); }
		CHECK(request(false,"")==S::Ok && written>4 && output[0]==anchor.current.revision);
		const std::string doc(reinterpret_cast<const char*>(output.data()+4),written-4);
		for(const auto key:{"bindings","key_check","device_ids","kc1-"}){ CHECK(doc.find(key)==std::string::npos); }
		return doc;
	};
	std::string edit(40,'\0'); edit[0]=2; edit.replace(4,32,32,'1'); edit[36]=4; edit[38]=4; edit+="notework";
	CHECK(request(true,edit)==S::Denied);
	read(); auto stale=edit; stale[0]=1; CHECK(request(true,stale)==S::Conflict && request(true,edit)==S::Denied);
	read(); grant(); CHECK(request(true,edit)==S::Denied);
	read(); unlock(); CHECK(request(true,edit)==S::Denied);
	read(); ++provider.catalog.revision; CHECK(request(true,edit)==S::Denied);
	read(); provider.mismatch=true; CHECK(request(true,edit)==S::Denied); provider.mismatch=false;
	read(); provider.repeat=true; CHECK(request(true,edit)==S::Denied); provider.repeat=false;
	read(); provider.changed=true; CHECK(request(true,edit)==S::Denied); provider.changed=false;
	read(); auto wrongRow=edit; wrongRow[4]='2'; CHECK(request(true,wrongRow)==S::Denied);
	read(); auto full=edit; full[36]=40; full.append(36,'a'); CHECK(request(true,full)==S::Failed);
	unlock(); CHECK(dispatch(false,"")==S::Ok); provider.invalidate(); CHECK(!router.permit(peer,t) && !finish(true)); grant();
	CHECK(anchor.current.revision==2);
	if(interactive){
		// 合成データを使う実ブラウザー試験専用。外部接続・任意経路・資格情報を受け付けない。
		unlock(); char type;
		while(std::cin.get(type)){
			if(type=='Q'){ break; }
			CHECK(type=='R'||type=='E');
			std::uint8_t bytes[2]{}; CHECK(std::cin.read(reinterpret_cast<char*>(bytes),2));
			const auto length=unsigned(bytes[0])+256u*bytes[1]; CHECK(length<=2600 && (type=='E'||!length));
			std::string data(length,0); if(length){ CHECK(std::cin.read(&data[0],length)); }
			flash.budget=Bytes; const auto status=request(type=='E',data);
			CHECK(status==S::Ok && written<=output.size());
			std::cout.put(static_cast<char>(written&255)); std::cout.put(static_cast<char>(written>>8));
			std::cout.write(reinterpret_cast<const char*>(output.data()),written); std::cout.flush();
		}
		CHECK(anchor.current.revision==3);
	}else{
		read(); CHECK(request(true,edit)==S::Ok && !written && request(true,edit)==S::Denied);
		const auto view=read(); CHECK(view.find("\"display_label\":\"work\"")!=std::string::npos && view.find("\"comment\":\"note\"")!=std::string::npos);
	}
	CHECK(anchor.current.revision==3 && inventory.load(loaded,n,revision,dek,aead,validator,yes) && revision==3);
	CHECK(InventoryMetadataValidator(id.data(),true).transition(reinterpret_cast<const std::uint8_t*>(result.data()),result.size(),loaded.data(),n));
	CHECK(store.load(plain,generation,dek,aead,yes) && store.decode(records,plain) && generation==3);
	CHECK(records[1].size==sizeof(unrelated) && !std::memcmp(records[1].data,unrelated,sizeof(unrelated)));
}
void testInventoryRekey(){
	using Images=VaultTransitionImages<N>; using Policy=VaultInventoryRekeyPolicy<N,2,Capacity,1>;
	const std::array<VaultSnapshotSpec,2> specs{{{1,Capacity},{4,16}}}; const std::array<std::uint32_t,1> independent{{4}},unknown{{5}};
	VaultBinding owner; owner.vault.fill(7); owner.generation=1; VaultDataBinding data{owner.vault,20,1}; const VaultSnapshot<N,2> format(specs);
	// Pythonの独立HMAC計算でDEK 0x11・保存庫ID 7に対応させた照合表を使う。
	std::string bound=beforeDoc;
	bound.replace(bound.find("ea7d1e56801c57f726901ad9818bfd706be4f6beb5a2536a33d1d0905805be57"),64,"862bc8483e4fbb3e880afc2d7d95a58b6b3114aea7150439b15eb8ffaf2c9409");
	bound.replace(bound.find("10a33f064024879885c4b08fb2763a8d375be251aaa5987d9e61cb80a3415dd2"),64,"7a19fd8cb21fa2c38bd9bf61dc2b99b1abb07d237f829213adf91710a76a22cb");
	const std::uint8_t unrelated[]={4,5,6,7}; const VaultSnapshot<N,2>::Records first{{{1,reinterpret_cast<const std::uint8_t*>(bound.data()),bound.size()},{4,unrelated,sizeof(unrelated)}}};
	SecretBuffer<32> dek,oldKey,newKey,token,nextToken,newDek,wrong; std::memset(dek.data(),0x11,32); std::memset(oldKey.data(),0x42,32); std::memset(newKey.data(),0x43,32); std::memset(wrong.data(),0x44,32);
	SecretBuffer<N> plain; Aead aead; Rng rng; auto yes=[](){ return true; }; Images current,next; VaultKeySlots slots;
	CHECK(vault_recovery_detail::prepare(slots,token,owner,oldKey,dek,nullptr,aead,rng) && encodeVaultSlots(current.slots,slots,owner));
	CHECK(format.encode(plain,first) && sealVaultData(current.data,data,dek,plain,aead,rng));
	const auto original=current; const auto untouched=next;
	auto rejected=[&](){ CHECK(next.slots==untouched.slots && next.data.bytes==untouched.data.bytes && zero(nextToken) && current.slots==original.slots && current.data.bytes==original.data.bytes); };
	CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,data,oldKey,newKey,format,aead,rng,Policy(specs,independent,owner.vault,false),yes)); rejected();
	CHECK(!prepareVaultRekeyImages(next,nextToken,current,owner,data,oldKey,newKey,format,aead,rng,Policy(specs,unknown,owner.vault,true),yes)); rejected();
	SecretBuffer<Capacity> detached; std::size_t size=99;
	CHECK(!prepareInventoryRekeyDocument(detached,size,first[0].data,first[0].size,wrong,owner.vault,true) && !size && zero(detached));
	CHECK(!prepareInventoryRekeyDocument(detached,size,reinterpret_cast<const std::uint8_t*>(beforeDoc),sizeof(beforeDoc)-1,dek,owner.vault,true) && !size && zero(detached));
	CHECK(prepareVaultRekeyImages(next,nextToken,current,owner,data,oldKey,newKey,format,aead,rng,Policy(specs,independent,owner.vault,true),yes));
	++owner.generation; ++data.generation; CHECK(decodeVaultSlots(slots,owner,next.slots.data(),next.slots.size()) && unwrapVaultKey(newDek,slots.owner,owner,newKey,aead));
	CHECK(!openVaultData(plain,data,dek,next.data.bytes.data(),next.data.bytes.size(),aead)); CHECK(openVaultData(plain,data,newDek,next.data.bytes.data(),next.data.bytes.size(),aead));
	VaultSnapshot<N,2>::Records views{}; CHECK(format.decode(views,plain) && views[1].size==sizeof(unrelated) && !std::memcmp(views[1].data,unrelated,sizeof(unrelated)));
	using namespace inventory_schema_detail; Document before(first[0].data,first[0].size),after(views[0].data,views[0].size);
	CHECK(before.read() && schema(before) && after.read() && schema(after) && before.rawEqual(before.get(1,"inventory"),after,after.get(1,"inventory")));
	CHECK(!after.count(after.get(1,"bindings")) && after.type(after.get(1,"key_check"))=='n');
	// 未照合の台帳は再交換時にそのまま維持する。
	CHECK(prepareInventoryRekeyDocument(detached,size,views[0].data,views[0].size,newDek,owner.vault,false) && size==views[0].size && !std::memcmp(detached.data(),views[0].data,size));
}
int main(int argc,char** argv){
	if(argc==2 && !std::strcmp(argv[1],"--synthetic-inventory")){ testAssociation(true); return 0; }
	if(argc==2 && !std::strcmp(argv[1],"--actions-ui")){ testAssociation(false,true,true,true); return 0; }
	if(argc==2 && !std::strcmp(argv[1],"--bound-ui")){ testAssociation(false,true); return 0; }
	if(argc!=1){ return 2; }
	testInventory(); testService(); testRoute(); testKeyGuard(); testPairedService(); testAssociation(); testAssociation(false,false,true); testAssociation(false,false,true,true); testInventoryRekey();
	std::cout<<"vault inventory PASS\n";
}
