#include "runtime.hpp"
#include "oath_cycle.hpp"
#include <manager_service.hpp>
#include <bound_registry_records.hpp>
#include <manager_vault_snapshot.hpp>
#include <hid_keyboard_port.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
constexpr std::size_t N=1536;
struct Dummy {};
// 保存形式は実Codecを使用する。暗号・Flash・アンカーの代替ではない。
struct Store {
	using Format=VaultSnapshot<N,4>; using Records=Format::Records;
	Format format{{{{1,32},{2,OathRecordBytes},{3,OathRecordBytes},{4,OathBindingImage<4>::Bytes}}}};
	SecretBuffer<N> image;
	std::uint32_t generation=0; unsigned loads=0;
	template<class A,class G> bool load(SecretBuffer<N>& out,std::uint32_t& gen,const SecretBuffer<32>&,A&,G guard){ ++loads; if(!generation || !guard()){ return false; } std::copy_n(image.data(),N,out.data()); gen=generation; return true; }
	bool decode(Records& records,const SecretBuffer<N>& snapshot){ return format.decode(records,snapshot); }
	template<class A,class R,class G> OwnerLogWrite provision(const SecretBuffer<32>&,const Records& records,A&,R&,G guard){ if(generation || !guard() || !format.encode(image,records)){ return OwnerLogWrite::Failed; } generation=1; return OwnerLogWrite::Saved; }
	template<class A,class R,class G> OwnerLogWrite replace(std::uint32_t expected,const SecretBuffer<32>&,const Records& records,A&,R&,G guard){ if(expected!=generation){ return OwnerLogWrite::Conflict; } if(!guard() || !format.encode(image,records)){ return OwnerLogWrite::Failed; } ++generation; return OwnerLogWrite::Saved; }
};
// 通常送信とOTPが同じHIDを利用する状態を模擬する。完了は次の周期に通知する。
struct Backend {
	Master& master; std::uint64_t usb=1,ticket=0; bool pending=false,complete=true;
	std::vector<std::vector<std::uint8_t>> sent;
	std::uint64_t session() const{ return usb; }
	std::uint8_t protocol() const{ return 1; }
	bool normalIdle() const{ return master.oathLogicalIdle(); }
	bool ready() const{ return usb && !pending; }
	std::uint64_t submit(std::uint64_t expected,std::uint8_t mode,const std::uint8_t* bytes,std::size_t size){ CHECK(ready() && expected==usb && mode==protocol()); pending=true; sent.emplace_back(bytes,bytes+size); return ++ticket; }
	OathHidCompletion completion(std::uint64_t t){ CHECK(t==ticket && pending); if(!complete){ return OathHidCompletion::Pending; } pending=false; return OathHidCompletion::Delivered; }
};
void testCycle(){
	Store store; Dummy aead,rng; SecretBuffer<32> dek; const auto guard=[](){ return true; };
	using Registry=OathBoundRegistryRecords<2,4>; using Vault=OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard),Registry>;
	const Registry registry({BoardId,Layers,KeyCount,ConfigAllowedKeys&~(ConfigEntryKeys|ConfigApprovalKeys|(1u<<20))});
	Vault vault(store,dek,aead,rng,guard,registry); CHECK(vault.provisionEmpty({{1,2,3,4}})==OwnerLogWrite::Saved);
	SecretBuffer<OathRecordBytes> rec; auto* p=rec.data(); p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(OathKind::Hotp); p[7]=6; p[10]=20; p[14]=1; p[288]='a'; p[544]=1;
	std::uint64_t id=0; CHECK(vault.insert(1,rec,id)==OwnerLogWrite::Saved && id==1); CHECK(vault.setBinding(2,0,3,id)==OwnerLogWrite::Saved);
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint64_t ms=100; const auto clock=[&](){ return ms; }; const auto now=[&](){ return static_cast<std::uint32_t>(ms); };
	const auto calculate=[](std::uint8_t,const std::uint8_t*,std::size_t,std::uint64_t counter,unsigned,std::uint32_t& code){ code=static_cast<std::uint32_t>(counter); return true; };
	using Service=OathManagerService<N,2,Store,Dummy,Dummy,decltype(clock),decltype(calculate),Registry>;
	Service service(access,owner,coordinator,lifecycle,store,aead,rng,clock,calculate,registry);
	std::array<Action,KeyCount*Layers> map{}; map[3]=key(4); map[4]=key(5); Master master(map,100,10,30);
	Backend backend{master,1,0,false,true,{}};
#ifdef SS44_NKRO_PREVIEW
	OathKeyboardPort<true,Backend> port(backend);
#else
	OathKeyboardPort<false,Backend> port(backend);
#endif
	OathHidSession<decltype(port),ManagerWriteCoordinator> session(port,coordinator);
	OathCycle<4,Master,Service,decltype(session)> cycle(master,service,session);
	bool allowed=true; SplitReleaseState remote=SplitReleaseState::Released; unsigned queued=0,normal=0; std::size_t row=0;
	const auto eligible=[&](){ return allowed; }; const auto usb=[&](){ return backend.usb; }; const auto remoteNow=[&](){ return remote; };
	const auto unlock=[&](){ CHECK(lifecycle.unlockFeature(1,now,guard,[](auto&){ return true; })); };
	const auto step=[&](std::uint32_t bits,bool relock=false){
		ms+=5; cycle.beforeScan(now(),1u<<20,now,usb,eligible,remoteNow);
		master.scan(now(),5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return (bits&(1u<<(row*Cols+c)))!=0; },[](std::size_t){}); master.tick(now());
		if(relock){ lifecycle.lockFeature(); unlock(); }
		if(cycle.afterScan(now,usb,eligible,remoteNow)){ ++queued; }
		if(cycle.allowNormalReport(now,usb,eligible,remoteNow)){ while(master.reports().front()){ master.reports().pop(); ++normal; } }
	};
	const auto steps=[&](std::uint32_t raw,unsigned n){ for(unsigned i=0;i<n;++i){ step(raw); } };
	CHECK(access.select(ManagerMode::Secure,true)); const auto login=owner.beginLogin(1,ManagerTransport::VerifiedHttps,now()); CHECK(login && owner.complete(1,login,true,now()));
	CHECK(lifecycle.configureFeature(true,false,{100000,200000})); unlock();
	steps(0,8); CHECK(service.physicalHidAvailable()); const auto loads=store.loads; steps(0,10); CHECK(store.loads==loads);
	std::uint8_t report[29]{}; unsigned reads=0;
	const auto readNormal=[&](std::uint8_t* out,std::uint16_t cap)->std::uint16_t{ CHECK(cap>=8); ++reads; out[2]=5; return 8; };
	CHECK(cycle.getReport(backend.usb,report,sizeof(report),readNormal)==8 && reads==1 && report[2]==5);
	const auto bit=1u<<3;
	// 生押下から安定押下に至る前の解除世代変更は、新規選択にならない。
	step(bit,true); steps(bit,4); steps(0,8); CHECK(!queued && store.generation==3 && backend.sent.empty());
	// 正常な押下・全解放と左右応答待ちから取得・配送へ進む。
	steps(bit,4); remote=SplitReleaseState::Waiting; steps(0,6); CHECK(!queued && store.generation==3);
	remote=SplitReleaseState::Released; steps(0,2); CHECK(queued==1 && store.generation==4 && cycle.blocked() && !backend.sent.empty());
	CHECK(!cycle.getReport(backend.usb,report,sizeof(report),readNormal) && reads==1);
	const auto sent=backend.sent.size(); remote=SplitReleaseState::Waiting; steps(0,8); CHECK(cycle.blocked() && backend.sent.size()<=sent+1);
	remote=SplitReleaseState::Released; steps(0,30); CHECK(!cycle.blocked() && backend.sent.size()==12 && queued==1 && store.generation==4);
	// 出力中に通常入力があれば新規数字を中止し、全解放後に通常キューを配送する。
	ms+=5000; steps(0,8); steps(bit,4); steps(0,4); CHECK(queued==2 && cycle.blocked());
	backend.complete=false; const auto normalBefore=normal; steps(1u<<4,4); CHECK(cycle.blocked() && normal==normalBefore);
	backend.complete=true; steps(1u<<4,6); CHECK(!cycle.blocked() && normal>normalBefore); steps(0,6);
	// 解除失効時とUSB切断時は通常キーへ戻る。旧選択を再使用しない。
	lifecycle.lockFeature(); steps(0,4); const auto old=normal; steps(bit,4); steps(0,4); CHECK(normal>=old+2 && queued==2);
	// 再接続後もOTPの押下が残り得る場合は、全解放の完了まで通常送信とGET_REPORTを拒否する。
	ms+=5000; unlock(); steps(0,8); steps(bit,4); steps(0,4); CHECK(queued==3 && cycle.blocked());
	CHECK(lifecycle.unlockManager(1,now,guard,[](auto&){ return true; }));
	const auto oldAccess=access.generation(); const auto before=backend.sent.size(); backend.usb=0; backend.pending=false;
	// GET_REPORTが周期処理より先に切断を観測しても、共有認証と両解除を失効させる。
	CHECK(!cycle.getReport(backend.usb,report,sizeof(report),readNormal) && access.mode()==ManagerMode::Restricted && access.generation()!=oldAccess);
	CHECK(!owner.sessionId(1,now()) && !lifecycle.managerLease(1,now()) && !lifecycle.featureLease(now()));
	steps(0,4); CHECK(cycle.blocked() && backend.sent.size()==before && !cycle.getReport(backend.usb,report,sizeof(report),readNormal));
	backend.usb=2; backend.complete=false; steps(1u<<4,4); CHECK(cycle.blocked() && backend.sent.size()==before+1); for(auto v:backend.sent.back()){ CHECK(!v); }
	backend.complete=true; steps(1u<<4,4); CHECK(!cycle.blocked() && cycle.getReport(backend.usb,report,sizeof(report),readNormal)==8 && reads==2 && queued==3);
	steps(0,8); steps(bit,4); steps(0,8); CHECK(queued==3 && !lifecycle.featureLease(now()));
	CHECK(access.select(ManagerMode::Secure,true)); const auto newLogin=owner.beginLogin(2,ManagerTransport::VerifiedHttps,now()); CHECK(newLogin && owner.complete(2,newLogin,true,now()));
	CHECK(lifecycle.unlockManager(2,now,guard,[](auto&){ return true; }) && lifecycle.unlockFeature(2,now,guard,[](auto&){ return true; }));
	steps(0,8); cycle.beforeScan(now(),1u<<20,now,usb,eligible,remoteNow); backend.usb=3;
	CHECK(!cycle.afterScan(now,usb,eligible,remoteNow) && access.mode()==ManagerMode::Restricted && !owner.sessionId(2,now()) && !lifecycle.managerLease(2,now()) && !lifecycle.featureLease(now()));
	steps(bit,4); steps(0,8); CHECK(queued==3 && store.generation==6);
}
int main(){ testCycle(); std::cout<<"SS44 OATH cycle PASS\n"; }
