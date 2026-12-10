#include <manager_http_route.hpp>
#include <keycore/manager_http_secure_owner_page.hpp>
#include <bound_registry_records.hpp>
#include <manager_vault_snapshot.hpp>
#include <vault_key.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
constexpr std::size_t N=1536;
struct Dummy {};
// 実スナップショットCodecと保存結果の模擬。暗号・Flash・アンカーの試験ではない。
struct Store {
	using Format=VaultSnapshot<N,4>; using Records=Format::Records;
	Format format{{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes},{4,OathBindingImage<4>::Bytes}}}};
	SecretBuffer<N> image;
	std::uint32_t generation=0; OwnerLogWrite result=OwnerLogWrite::Saved; bool fault=false, revoke=false; unsigned loads=0; bool& permit; const SecretBuffer<32>* expectedKey=nullptr;
	explicit Store(bool& p):permit(p){}
	template<class A,class G> bool load(SecretBuffer<N>& out,std::uint32_t& gen,const SecretBuffer<32>& dek,A&,G guard){ ++loads; if(!keyMatches(dek) || fault || !generation || !guard()){ return false; } std::copy_n(image.data(),N,out.data()); gen=generation; return true; }
	bool keyMatches(const SecretBuffer<32>& dek) const{ return !expectedKey || std::equal(dek.data(),dek.data()+dek.size(),expectedKey->data()); }
	bool decode(Records& records,const SecretBuffer<N>& snapshot){ return format.decode(records,snapshot); }
	template<class A,class R,class G> OwnerLogWrite provision(const SecretBuffer<32>& dek,const Records& records,A&,R&,G guard){ if(!keyMatches(dek)){ return OwnerLogWrite::Failed; } if(generation){ return OwnerLogWrite::Conflict; } if(!guard() || !format.encode(image,records)){ return OwnerLogWrite::Failed; } generation=1; return OwnerLogWrite::Saved; }
	template<class A,class R,class G> OwnerLogWrite replace(std::uint32_t expected,const SecretBuffer<32>& dek,const Records& records,A&,R&,G guard){
		if(!keyMatches(dek)){ return OwnerLogWrite::Failed; }
		if(fault){ return OwnerLogWrite::Uncertain; } if(expected!=generation){ return OwnerLogWrite::Conflict; } if(!guard()){ return OwnerLogWrite::Denied; }
		if(result==OwnerLogWrite::Saved || result==OwnerLogWrite::Uncertain){ CHECK(format.encode(image,records)); ++generation; }
		if(result==OwnerLogWrite::Uncertain){ fault=true; } if(revoke){ permit=false; } return result;
	}
};
// 完了通知は模擬USBとし、通常入力排他・実TinyUSB接続は別途試験する。
struct HidPort {
	std::uint64_t& usb; bool held=false; unsigned count=0; std::uint64_t ticket=0; std::array<std::uint8_t,32> reports{};
	explicit HidPort(std::uint64_t& s):usb(s){}
	bool blocked() const{ return held; }
	bool acquire(std::uint64_t s){ if(held || !s || s!=usb){ return false; } held=true; return true; }
	bool live(std::uint64_t s){ return held && s==usb; }
	std::uint64_t submit(std::uint64_t s,std::uint8_t usage){ CHECK(live(s) && count<reports.size()); reports[count++]=usage; return ++ticket; }
	OathHidCompletion completion(std::uint64_t s,std::uint64_t t){ CHECK(live(s) && t==ticket); return OathHidCompletion::Delivered; }
	void finish(std::uint64_t,bool){ held=false; }
	void pollDrain(){}
};
void make(SecretBuffer<OathRecordBytes>& b,char name,OathKind kind){ auto* p=b.data(); p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(kind); p[7]=6; if(kind==OathKind::Totp){ p[8]=30; } p[10]=20; p[14]=1; p[288]=name; p[544]=1; }
void testBindings(){
	bool permit=true; Store store(permit); Dummy aead,rng; SecretBuffer<32> dek; const auto guard=[&](){ return permit; };
	using Registry=OathBoundRegistryRecords<2,4>; using Vault=OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard),Registry>;
	const Registry registry({0x53533434u,5,44,0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))});
	Vault vault(store,dek,aead,rng,guard,registry); CHECK(vault.provisionEmpty({{1,2,3,4}})==OwnerLogWrite::Saved);
	SecretBuffer<OathRecordBytes> a,b; make(a,'a',OathKind::Hotp); make(b,'b',OathKind::Hotp); std::uint64_t id=0;
	CHECK(vault.insert(1,a,id)==OwnerLogWrite::Saved && id==1); CHECK(vault.insert(2,b,id)==OwnerLogWrite::Saved && id==2);
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint64_t ms=100,usb=1; const auto clock=[&](){ return ms; }; const auto now=[&](){ return static_cast<std::uint32_t>(ms); };
	const auto calculate=[](std::uint8_t,const std::uint8_t*,std::size_t,std::uint64_t counter,unsigned,std::uint32_t& code){ code=static_cast<std::uint32_t>(counter); return true; };
	using Service=OathManagerService<N,2,Store,Dummy,Dummy,decltype(clock),decltype(calculate),Registry>;
	Service service(access,owner,coordinator,lifecycle,store,aead,rng,clock,calculate,registry);
	CHECK(access.select(ManagerMode::Secure,true)); ManagerHttpPeer p{1,access.generation(),ManagerTransport::VerifiedHttps,true,1};
	const auto login=owner.beginLogin(1,p.transport,now()); CHECK(login && owner.complete(1,login,true,now()));
	CHECK(lifecycle.unlockManager(1,now,guard,[](auto&){ return true; })); CHECK(lifecycle.configureFeature(true,false,{100000,200000})); CHECK(lifecycle.unlockFeature(1,now,guard,[](auto&){ return true; }));
	OathManagerReply reply; OathManagerRequest request{ManagerWriteKind::SetOtpBinding,3,1,0,0,false,0,3};
	const auto auth=[&](std::uint64_t r){ const auto attempt=service.beginReauth(p,r); CHECK(attempt); const auto ticket=coordinator.beginAuthentication(p.channel,p.transport,attempt,now()); CHECK(ticket && owner.complete(p.channel,attempt,true,now()) && coordinator.finishAuthentication(ticket,true)); };
	auto reserved=service.prepare(p,request); CHECK(reserved); auth(reserved); CHECK(service.commit(p,reserved,reply)==OwnerLogWrite::Denied && store.generation==3);
	reserved=service.prepare(p,request); CHECK(reserved && coordinator.physical(1,now())); CHECK(service.commit(p,reserved,reply)==OwnerLogWrite::Denied && store.generation==3);
	reserved=service.prepare(p,request); CHECK(reserved); auth(reserved); CHECK(coordinator.physical(2,now())); CHECK(service.commit(p,reserved,reply)==OwnerLogWrite::Saved && store.generation==4);
	CHECK(service.commit(p,reserved,reply)==OwnerLogWrite::Denied);
	OathKeyBindings<4> map; bool eligible=true; const auto sync=[&](){ return service.syncPhysicalBindings(map,[&](){ return eligible; }); };
	CHECK(!service.physicalHidAvailable()); CHECK(sync() && map.lookup(0,3)==1 && service.physicalHidAvailable());
	const auto loads=store.loads; for(unsigned i=0;i<100;++i){ ++ms; CHECK(sync()); } CHECK(store.loads==loads);
	// 永続割当の変更後に旧RAM割当からOTPを生成できない。
	request.generation=4; request.id=2; reserved=service.prepare(p,request); CHECK(reserved); auth(reserved); CHECK(coordinator.physical(3,now())); CHECK(service.commit(p,reserved,reply)==OwnerLogWrite::Saved && store.generation==5);
	HidPort port(usb); OathHidSession<HidPort,ManagerWriteCoordinator> hid(port,coordinator);
	const auto sample=[&](std::uint64_t keys){ ++ms; return service.samplePhysicalHid(map,keys,hid,[&](){ return usb; },[](){ return 0u; },[](){ return true; }); };
	CHECK(!sample(0) && !sample(1u<<3) && !sample(0) && !hid.blocked() && store.generation==5 && !port.count);
	CHECK(!service.physicalHidAvailable()); eligible=false; CHECK(!sync() && !map.lookup(0,3)); eligible=true; CHECK(sync() && map.lookup(0,3)==2 && service.physicalHidAvailable());
	ms+=5000; CHECK(!sample(0) && !sample(1u<<3) && sample(0) && hid.blocked() && store.generation==6); hid.cancel();
	// 同じ登録IDが他位置にあっても割当のない物理位置からは取得しない。
	CHECK(map.set(0,4,2)); ms+=5000; CHECK(!sample(0) && !sample(1u<<4) && !sample(0) && !hid.blocked() && store.generation==6);
	CHECK(sync() && !map.lookup(0,4));
	// 配送中の失効は中止し、同じキーを再解除後に自動出力しない。
	CHECK(!sample(0) && !sample(1u<<3) && sample(0) && hid.blocked() && store.generation==7);
	lifecycle.lockFeature(); CHECK(!sync() && !map.lookup(0,3) && !service.physicalHidAvailable());
	CHECK(service.tickHid(hid,[&](){ return usb; },map,[](){ return 0u; },[](){ return true; })==OathHidResult::Aborted && !hid.blocked());
	CHECK(lifecycle.unlockFeature(1,now,guard,[](auto&){ return true; })); CHECK(sync() && map.lookup(0,3)==2);
	CHECK(!sample(1u<<3) && !sample(0) && store.generation==7);
	// 結果不明では再読込を拒否し、解除済み鍵を破棄する。
	request.generation=7; request.id=1; reserved=service.prepare(p,request); CHECK(reserved); auth(reserved); CHECK(coordinator.physical(4,now()));
	store.result=OwnerLogWrite::Uncertain; CHECK(service.commit(p,reserved,reply)==OwnerLogWrite::Uncertain && store.generation==8);
	CHECK(!sync() && !map.lookup(0,3) && !lifecycle.featureLease(now()));
	store.fault=false; store.result=OwnerLogWrite::Saved; CHECK(!sync()); CHECK(lifecycle.unlockFeature(1,now,guard,[](auto&){ return true; })); CHECK(sync() && map.lookup(0,3)==1);
	const auto lastLoads=store.loads; ms+=99999; CHECK(sync() && store.loads==lastLoads); ++ms; CHECK(!sync() && !map.lookup(0,3) && !service.physicalHidAvailable());
	
}

// 画面描画は別試験とし、Secureページの実API許可リストを通す。
struct ApiUi { static constexpr bool OathEnabled=true; };
struct ApiPort { bool trusted=true, productReady=true; bool oathProductReady(){ return productReady; } std::uint32_t now=0; bool secureReady(){ return trusted; } std::uint32_t clock(){ return now; } };
// 所有者関連の経路は本試験で直接処理せず、誤配送時には失敗する。
ManagerHttpRoute otherRoute(ApiPort& port){
	return {&port,[](const ManagerHttpRequest&){ return true; },[](void*,const ManagerHttpRequest&,const ManagerHttpPeer&,std::uint32_t,std::uint8_t*,std::size_t,std::size_t&)->ManagerHttpStatus{ CHECK(false); return ManagerHttpStatus::Failed; },[](void*,const ManagerHttpPeer&,std::uint32_t){ return false; },[](void*,std::uint64_t,bool,std::uint32_t){},[](void*,std::uint64_t){}};
}
void testHttp(){
	using S=ManagerHttpStatus; bool permit=true; Store store(permit); Dummy aead,rng; SecretBuffer<32> dek; const auto guard=[&](){ return permit; };
	using Registry=OathBoundRegistryRecords<2,4>; using Vault=OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard),Registry>;
	const Registry registry({0x53533434u,5,44,0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))});
	Vault vault(store,dek,aead,rng,guard,registry); CHECK(vault.provisionEmpty({{1,2,3,4}})==OwnerLogWrite::Saved);
	SecretBuffer<OathRecordBytes> a; make(a,'a',OathKind::Hotp); std::uint64_t id=0; CHECK(vault.insert(1,a,id)==OwnerLogWrite::Saved && id==1);
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint64_t ms=100; const auto clock=[&](){ return ms; }; const auto now=[&](){ return static_cast<std::uint32_t>(ms); };
	const auto calculate=[](std::uint8_t,const std::uint8_t*,std::size_t,std::uint64_t counter,unsigned,std::uint32_t& code){ code=static_cast<std::uint32_t>(counter); return true; };
	using Service=OathManagerService<N,2,Store,Dummy,Dummy,decltype(clock),decltype(calculate),Registry>;
	Service service(access,owner,coordinator,lifecycle,store,aead,rng,clock,calculate,registry);
	using Http=OathManagerHttpRoute<Service,decltype(clock)>;
	Http http(access,owner,lifecycle,coordinator,service,clock); ApiPort port; const auto other=otherRoute(port);
	using Page=ManagerHttpSecureOwnerPage<ApiPort,ApiUi>;
	Page page(access,port,other,other,other,other,http.route());
	ManagerHttpSecureOwnerPage<ApiPort> normal(access,port,other,other,other,other,http.route());
	auto legacyRoute=http.route(); legacyRoute.matches=[](const ManagerHttpRequest& r){ return Http::matches(r) && !r.path.equals("/api/v1/oath-bindings"); };
	Page legacy(access,port,other,other,other,other,legacyRoute),missing(access,port,other,other,other,other);
	CHECK(access.select(ManagerMode::Basic,true)); ManagerHttpPeer p{1,access.generation(),ManagerTransport::Http,true,1}; std::array<std::uint8_t,128> out{}; std::size_t written=0;
	const auto dispatch=[&](const char* path,const std::uint8_t* data=nullptr,std::size_t size=0,std::size_t cap=128){ ++p.connection; ManagerHttpRequest r{true,{path,std::strlen(path)},{reinterpret_cast<const char*>(data),size}}; port.now=now(); return page.api(r,p,now(),out.data(),cap,written); };
	const auto complete=[&](bool delivered=true){ port.now=now(); const bool ok=delivered && page.permit(p); page.responseComplete(p.connection,delivered); return ok; };
	const auto get=[&](unsigned at,unsigned n){ std::uint64_t v=0; for(unsigned i=0;i<n;++i){ v|=std::uint64_t(out[at+i])<<(8*i); } return v; };
	const auto put=[](std::uint8_t* data,std::uint64_t v,unsigned n){ for(unsigned i=0;i<n;++i){ data[i]=static_cast<std::uint8_t>(v>>(8*i)); } };
	const auto list=[&](){ return dispatch("/api/v1/oath-bindings"); };
	CHECK(list()==S::Denied && !written); complete(); CHECK(access.select(ManagerMode::Secure,true)); p.generation=access.generation(); p.transport=ManagerTransport::VerifiedHttps;
	const auto login=owner.beginLogin(1,p.transport,now()); CHECK(login && owner.complete(1,login,true,now())); CHECK(list()==S::Denied); complete();
	CHECK(lifecycle.unlockManager(1,now,guard,[](auto&){ return true; }));
	const std::uint8_t unlockFeature=7; CHECK(dispatch("/api/v1/oath-prepare",&unlockFeature,1)==S::Denied); complete();
	const auto checkPage=[&](auto& target,const char* path,S expected){ ++p.connection; port.now=now(); CHECK(target.api({true,{path,std::strlen(path)},{}},p,now(),out.data(),out.size(),written)==expected); if(expected==S::Ok){ CHECK(target.permit(p)); }else{ CHECK(!written); } target.responseComplete(p.connection,true); };
	checkPage(normal,"/api/v1/oath-bindings",S::NotFound); checkPage(legacy,"/api/v1/oath-bindings",S::NotFound); checkPage(legacy,"/api/v1/oath-list",S::Ok); checkPage(missing,"/api/v1/oath-bindings",S::Denied);
	checkPage(page,"/api/v1/oath-export",S::NotFound); port.trusted=false; CHECK(list()==S::Denied && !written); complete(); port.trusted=true;
	CHECK(list()==S::Ok && written==12+OathBindingImage<4>::Bytes && get(0,4)==2 && get(4,8)==(0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))) && out[12]=='K' && out[15]=='B' && !out[24] && complete());
	std::array<std::uint8_t,15> body{}; body[0]=6; put(body.data()+1,2,4); put(body.data()+5,1,8); body[14]=3;
	CHECK(dispatch("/api/v1/oath-prepare",body.data(),14)==S::Invalid); complete();
	body[13]=32; CHECK(dispatch("/api/v1/oath-prepare",body.data(),15)==S::Invalid); complete(); body[13]=0;
	std::array<std::uint8_t,8> token{};
	const auto prepare=[&](){ CHECK(dispatch("/api/v1/oath-prepare",body.data(),body.size())==S::Ok && written==8); put(token.data(),get(0,8),8); CHECK(complete()); };
	const auto auth=[&](){ CHECK(dispatch("/api/v1/oath-auth-begin",token.data(),8)==S::Ok && written==4); const auto attempt=static_cast<std::uint32_t>(get(0,4)); CHECK(complete()); const auto lock=coordinator.beginAuthentication(p.channel,p.transport,attempt,now()); CHECK(lock && owner.complete(p.channel,attempt,true,now()) && coordinator.finishAuthentication(lock,true)); };
	const auto commit=[&](){ return dispatch("/api/v1/oath-commit",token.data(),8); };
	prepare(); auth(); CHECK(commit()==S::Denied && !written && store.generation==2); complete();
	prepare(); auth(); CHECK(coordinator.physical(1,now())); CHECK(commit()==S::Ok && written==9 && complete() && store.generation==3);
	CHECK(list()==S::Ok && get(0,4)==3 && out[24]==1 && out[29]==3 && get(30,8)==1 && complete());
	prepare(); auth(); CHECK(coordinator.physical(2,now())); CHECK(commit()==S::Conflict && !written); complete();
	put(body.data()+1,3,4); put(body.data()+5,0,8); prepare(); auth(); CHECK(coordinator.physical(3,now())); CHECK(commit()==S::Ok && complete() && store.generation==4);
	CHECK(list()==S::Ok && get(0,4)==4 && !out[24]); lifecycle.lockManager(); CHECK(!page.permit(p) && !complete()); CHECK(list()==S::Denied && !written); complete();
}
void testDerivedKey(){
	SecretBuffer<32> root,dek,other,zero; for(unsigned i=0;i<32;++i){ root.data()[i]=static_cast<std::uint8_t>(i+1); }
	const std::array<std::uint8_t,16> vaultId{{0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1a,0x1b,0x1c,0x1d,0x1e,0x1f}};
	const OathVaultKey key(vaultId,0x10203040u);
	const std::array<std::uint8_t,32> expected{{0x58,0x78,0x42,0x9c,0x37,0x4d,0x82,0x20,0x1c,0xf4,0xe2,0xe8,0x36,0x70,0xbd,0x02,0xd8,0xc4,0x62,0x7d,0xb0,0x4d,0x4f,0xa5,0xd8,0x83,0xc0,0xe0,0x6e,0x55,0x44,0xa4}};
	CHECK(key.derive(dek,root) && std::equal(expected.begin(),expected.end(),dek.data()));
	CHECK(!key.derive(root,root) && root.data()[0]==1);
	CHECK(OathVaultKey(vaultId,0x10203041u).derive(other,root) && !std::equal(expected.begin(),expected.end(),other.data()));
	auto different=vaultId; different[0]^=1; CHECK(OathVaultKey(different,0x10203040u).derive(other,root) && !std::equal(expected.begin(),expected.end(),other.data()));
	CHECK(!key.derive(other,zero) && std::equal(other.data(),other.data()+other.size(),zero.data()));
	CHECK(!OathVaultKey({},1).derive(other,root) && !OathVaultKey(vaultId,0).derive(other,root));
	// 初回登録・Manager・用途限定解除から同じOATH鍵だけを保存庫へ渡す。
	bool permit=true; Store store(permit); store.expectedKey=&dek; Dummy aead,rng; const auto guard=[&](){ return permit; };
	using Registry=OathBoundRegistryRecords<2,4>; using Vault=OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard),Registry>;
	const Registry registry({0x53533434u,5,44,0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))});
	Vault wrong(store,root,aead,rng,guard,registry); CHECK(wrong.provisionEmpty({{1,2,3,4}})==OwnerLogWrite::Failed);
	Vault vault(store,dek,aead,rng,guard,registry); CHECK(vault.provisionEmpty({{1,2,3,4}})==OwnerLogWrite::Saved);
	SecretBuffer<OathRecordBytes> a; make(a,'a',OathKind::Hotp); std::uint64_t id=0; CHECK(vault.insert(1,a,id)==OwnerLogWrite::Saved && id==1 && vault.setBinding(2,0,3,id)==OwnerLogWrite::Saved);
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint64_t ms=100; const auto clock=[&](){ return ms; }; const auto now=[&](){ return static_cast<std::uint32_t>(ms); };
	const auto calculate=[](std::uint8_t,const std::uint8_t*,std::size_t,std::uint64_t counter,unsigned,std::uint32_t& code){ code=static_cast<std::uint32_t>(counter); return true; };
	using Service=OathManagerService<N,2,Store,Dummy,Dummy,decltype(clock),decltype(calculate),Registry,OathVaultKey>;
	Service service(access,owner,coordinator,lifecycle,store,aead,rng,clock,calculate,registry,key);
	CHECK(access.select(ManagerMode::Secure,true)); ManagerHttpPeer p{1,access.generation(),ManagerTransport::VerifiedHttps,true,1}; const auto login=owner.beginLogin(1,p.transport,now()); CHECK(login && owner.complete(1,login,true,now()));
	const auto loadRoot=[&](SecretBuffer<32>& out){ std::copy_n(root.data(),root.size(),out.data()); return true; };
	CHECK(lifecycle.unlockManager(1,now,guard,loadRoot));
	using S=ManagerHttpStatus; using Http=OathManagerHttpRoute<Service,decltype(clock)>;
	Http http(access,owner,lifecycle,coordinator,service,clock); ApiPort api; const auto otherApi=otherRoute(api); ManagerHttpProductOwnerPage<ApiPort,ApiUi> page(access,api,otherApi,otherApi,otherApi,otherApi,http.route());
	std::array<std::uint8_t,128> reply{}; std::size_t written=0; std::array<std::uint8_t,8> token{}; const std::uint8_t unlock[]={7};
	const auto call=[&](const char* path,const std::uint8_t* data,std::size_t size){ ++p.connection; api.now=now(); return page.api({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(data),size}},p,now(),reply.data(),reply.size(),written); };
	const auto complete=[&](bool delivered=true){ api.now=now(); const bool ok=delivered && page.permit(p); page.responseComplete(p.connection,delivered); return ok; };
	const auto prepare=[&](){ CHECK(call("/api/v1/oath-prepare",unlock,1)==S::Ok && written==8); std::copy_n(reply.data(),8,token.data()); CHECK(complete()); };
	const auto auth=[&](){ CHECK(call("/api/v1/oath-auth-begin",token.data(),8)==S::Ok && written==4); std::uint32_t attempt=0; for(unsigned i=0;i<4;++i){ attempt|=std::uint32_t(reply[i])<<(8*i); } CHECK(complete()); const auto ticket=coordinator.beginAuthentication(p.channel,p.transport,attempt,now()); CHECK(ticket && owner.complete(p.channel,attempt,true,now()) && coordinator.finishAuthentication(ticket,true)); };
	const auto commit=[&](){ return call("/api/v1/oath-commit",token.data(),8); };
	const auto state=[&](unsigned expected){ CHECK(call("/api/v1/oath-feature-status",nullptr,0)==S::Ok && written==1 && reply[0]==expected && complete()); };
	api.productReady=false;
	CHECK(call("/api/v1/oath-feature-status",nullptr,0)==S::Denied && !written);
	api.productReady=true;
	CHECK(call("/api/v1/oath-feature-status",nullptr,0)==S::Ok && written==1);
	api.productReady=false; CHECK(!page.permit(p));
	api.productReady=true; CHECK(!complete());
	state(0); CHECK(call("/api/v1/oath-prepare",unlock,1)==S::Denied && !written); complete(); CHECK(lifecycle.configureFeature(true,false,{100000,200000})); state(1);
	CHECK(call("/api/v1/oath-prepare",unlock,0)==S::Invalid); complete();
	prepare(); CHECK(coordinator.physical(1,now())); CHECK(commit()==S::Denied && !lifecycle.featureLease(now())); complete();
	prepare(); auth(); CHECK(commit()==S::Denied && !lifecycle.featureLease(now())); complete();
	Service::Entries entries{}; std::uint32_t generation=0; CHECK(service.list(p,entries,generation) && generation==3 && entries[0].id==1);
	CHECK(!lifecycle.featureLease(now())); OathKeyBindings<4> bindings;
	CHECK(lifecycle.unlockFeature(1,now,guard,loadRoot)); CHECK(!service.syncPhysicalBindings(bindings,guard) && !lifecycle.featureLease(now()));
	// 未配送の解除は利用できず、失敗通知と期限切れで鍵を消去する。
	prepare(); auth(); CHECK(coordinator.physical(2,now())); CHECK(commit()==S::Ok && written==9 && lifecycle.featureLease(now())); CHECK(!service.physicalHidAvailable() && !service.syncPhysicalBindings(bindings,guard));
	CHECK(!complete(false) && !lifecycle.featureLease(now()));
	prepare(); auth(); CHECK(coordinator.physical(3,now())); CHECK(commit()==S::Ok && lifecycle.featureLease(now())); ms+=5000; service.poll(); CHECK(!complete() && !lifecycle.featureLease(now()));
	prepare(); auth(); CHECK(coordinator.physical(4,now())); CHECK(commit()==S::Ok && lifecycle.featureLease(now())); const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido)); CHECK(!complete() && !lifecycle.featureLease(now()));
	prepare(); auth(); CHECK(coordinator.physical(5,now())); CHECK(commit()==S::Ok && lifecycle.featureLease(now())); CHECK(!service.syncPhysicalBindings(bindings,guard)); CHECK(complete() && service.syncPhysicalBindings(bindings,guard) && bindings.lookup(0,3)==1);
	std::uint64_t usb=1; HidPort port(usb); OathHidSession<HidPort,ManagerWriteCoordinator> hid(port,coordinator);
	const auto sample=[&](std::uint64_t pressed){ ++ms; return service.samplePhysicalHid(bindings,pressed,hid,[&](){ return usb; },[](){ return 0u; },guard); };
	CHECK(!sample(0) && !sample(1u<<3) && sample(0) && hid.blocked() && store.generation==4); hid.cancel();
	CHECK(service.list(p,entries,generation) && generation==4 && entries[0].id==1);
	// 物理出力の追加再認証は固定ID・同じ解除世代・配送確認に拘束する。
	std::array<std::uint8_t,17> policy{}; policy[0]=10; policy[1]=4; policy[5]=1; policy[13]=15; policy[14]=4; policy[16]=1;
	const auto reserve=[&](const std::uint8_t* data,std::size_t size){ CHECK(call("/api/v1/oath-prepare",data,size)==S::Ok && written==8); std::copy_n(reply.data(),8,token.data()); CHECK(complete()); };
	reserve(policy.data(),policy.size()); auth(); CHECK(commit()==S::Ok && complete() && store.generation==5); CHECK(service.syncPhysicalBindings(bindings,guard));
	const std::uint8_t fresh[]={11,1,0,0,0,0,0,0,0},wrongId[]={11,2,0,0,0,0,0,0,0};
	const auto press=[&](){ if(!service.syncPhysicalBindings(bindings,guard)){ return false; } return sample(0) || sample(1u<<3) || sample(0); };
	ms+=5000; CHECK(!press() && store.generation==5);
	reserve(wrongId,sizeof(wrongId)); auth(); CHECK(commit()==S::Denied && !written); complete();
	reserve(fresh,sizeof(fresh)); CHECK(commit()==S::Denied && !written); complete();
	reserve(fresh,sizeof(fresh)); auth(); CHECK(commit()==S::Ok && written==9 && !service.physicalHidAvailable() && !press()); CHECK(!complete(false));
	ms+=5000; CHECK(!press() && store.generation==5);
	reserve(fresh,sizeof(fresh)); auth(); CHECK(commit()==S::Ok && complete()); ms+=30000; service.poll(); CHECK(!press() && store.generation==5); ms+=5000;
	reserve(fresh,sizeof(fresh)); auth(); CHECK(commit()==S::Ok && complete());
	CHECK(!sample(1u<<3) && !sample(0)); // 承認前から押下済みのキーは選択として扱わない。
	CHECK(press() && hid.blocked() && store.generation==6); hid.cancel();
	ms+=5000; CHECK(!press() && store.generation==6); // 一度消費した証拠は使わない。
	reserve(fresh,sizeof(fresh)); auth(); CHECK(commit()==S::Ok && complete()); lifecycle.lockManager(); CHECK(!press() && store.generation==6);
	CHECK(lifecycle.unlockManager(1,now,guard,loadRoot)); ms+=5000;
	reserve(fresh,sizeof(fresh)); auth(); CHECK(commit()==S::Ok && complete()); CHECK(press() && store.generation==7);
	lifecycle.lockManager(); CHECK(service.tickHid(hid,[&](){ return usb; },bindings,[](){ return 0u; },guard)==OathHidResult::Aborted && !hid.blocked());
	state(2); lifecycle.lockManager(); state(2);
	CHECK(call("/api/v1/oath-feature-lock",unlock,1)==S::Invalid && lifecycle.featureLease(now())); complete();
	CHECK(call("/api/v1/oath-feature-lock",nullptr,0)==S::Ok && written==1 && reply[0]==1 && !lifecycle.featureLease(now())); CHECK(!complete(false)); state(1);
	CHECK(!service.syncPhysicalBindings(bindings,guard) && !bindings.lookup(0,3));
	CHECK(lifecycle.unlockManager(1,now,guard,loadRoot));
	prepare(); auth(); CHECK(coordinator.physical(6,now())); CHECK(commit()==S::Ok && complete());
	CHECK(call("/api/v1/oath-feature-status",nullptr,0)==S::Ok && reply[0]==2); lifecycle.lockFeature(); CHECK(!complete()); state(1);
	prepare(); auth(); CHECK(coordinator.physical(7,now())); CHECK(commit()==S::Ok && complete());
	CHECK(call("/api/v1/oath-feature-lock",nullptr,0)==S::Ok && reply[0]==1 && complete());
	prepare(); auth(); CHECK(coordinator.physical(8,now())); CHECK(call("/api/v1/oath-feature-lock",nullptr,0)==S::Ok && complete()); CHECK(commit()==S::Denied); complete();
	// 破損した最新保存庫では解除を成立させない。旧解除も破棄する。
	store.fault=true; prepare(); auth(); CHECK(coordinator.physical(9,now())); CHECK(commit()==S::Failed && !lifecycle.featureLease(now())); complete();
}
int main(){ testBindings(); testHttp(); testDerivedKey(); std::cout<<"OATH bound Manager PASS\n"; }
