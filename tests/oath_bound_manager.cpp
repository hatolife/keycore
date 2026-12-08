#include <manager_service.hpp>
#include <bound_registry_records.hpp>
#include <manager_vault_snapshot.hpp>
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
	std::uint32_t generation=0; OwnerLogWrite result=OwnerLogWrite::Saved; bool fault=false, revoke=false; unsigned loads=0; bool& permit;
	explicit Store(bool& p):permit(p){}
	template<class A,class G> bool load(SecretBuffer<N>& out,std::uint32_t& gen,const SecretBuffer<32>&,A&,G guard){ ++loads; if(fault || !generation || !guard()){ return false; } std::copy_n(image.data(),N,out.data()); gen=generation; return true; }
	bool decode(Records& records,const SecretBuffer<N>& snapshot){ return format.decode(records,snapshot); }
	template<class A,class R,class G> OwnerLogWrite provision(const SecretBuffer<32>&,const Records& records,A&,R&,G guard){ if(generation){ return OwnerLogWrite::Conflict; } if(!guard() || !format.encode(image,records)){ return OwnerLogWrite::Failed; } generation=1; return OwnerLogWrite::Saved; }
	template<class A,class R,class G> OwnerLogWrite replace(std::uint32_t expected,const SecretBuffer<32>&,const Records& records,A&,R&,G guard){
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
int main(){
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
	std::cout<<"OATH bound Manager PASS\n";
}
