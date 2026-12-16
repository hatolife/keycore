#include "runtime.hpp"
#include "oath_usb_runtime.hpp"
#include "oath_layer_master.hpp"
#include "test_oath_store.hpp"
#include <manager_service.hpp>
#include <device/dcd.h>
#include <otp.hpp>
#include <cstdlib>
#include <iostream>
#include <type_traits>
using namespace ss44;
using namespace keycore;
using namespace ss44_test;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// USBドライバのみ模擬する。実際の接続世代・配送ticketと完了通知を使い、コードは出力しない。
namespace {
constexpr std::uint8_t Endpoint=0x82;
std::uint8_t instance=2;
bool mounted=true,waiting=false,neutral=true;
unsigned count=0,width=0;
void complete(){
	if(!waiting){ return; }
	const auto ticket=keycore_usb_oath_stamp(Endpoint);
	CHECK(ticket && !keycore_usb_oath_stamp(Endpoint));
	keycore_usb_oath_transfer(ticket,Endpoint,true,width); waiting=false;
}
struct Board {
	std::uint64_t& ms; bool ready=true,quiet=true; std::uint32_t reserved=1u<<20; SplitReleaseState right=SplitReleaseState::Released;
	bool protectedReady(){ return ready; }
	bool eligible(){ return quiet; }
	std::uint32_t clock(){ return static_cast<std::uint32_t>(ms); }
	std::uint32_t reservedKeys(){ return reserved; }
	SplitReleaseState remote(){ return right; }
};
}
extern "C" std::uint8_t keycore_oath_keyboard_endpoint(){ return Endpoint; }
bool tud_task_event_ready(){ return false; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return false; }
bool tud_hid_n_ready(std::uint8_t i){ CHECK(i==instance); return mounted && !waiting; }
std::uint8_t tud_hid_n_get_protocol(std::uint8_t i){ CHECK(i==instance); return 1; }
bool tud_hid_n_report(std::uint8_t i,std::uint8_t report,const void* bytes,std::uint16_t n){
	CHECK(i==instance && !report && !waiting && mounted && bytes);
#ifdef SS44_NKRO_PREVIEW
	CHECK(n==29);
#else
	CHECK(n==8);
#endif
	const auto* data=static_cast<const std::uint8_t*>(bytes);
	neutral=true;
	for(std::size_t j=0;j<n;++j){ if(data[j]){ neutral=false; } }
	++count; waiting=true; width=n;
	return true;
}
#if SS44_OATH_LAYER_TEST
constexpr unsigned TargetLayer=1;
using Input=OathLayerMaster<Master,Board>;
#else
constexpr unsigned TargetLayer=0;
using Input=Master;
#endif
int main(){
	Store store; Dummy aead,rng; SecretBuffer<32> dek; const auto guard=[](){ return true; };
	using Registry=OathBoundRegistryRecords<2,4>; using Vault=OathRegistryVault<N,2,Store,Dummy,Dummy,decltype(guard),Registry>;
	const Registry registry({BoardId,Layers,KeyCount,ConfigAllowedKeys&~(ConfigEntryKeys|ConfigApprovalKeys|(1u<<20))});
	Vault vault(store,dek,aead,rng,guard,registry); CHECK(vault.provisionEmpty({{1,2,3,4}})==OwnerLogWrite::Saved);
	SecretBuffer<OathRecordBytes> rec; auto* p=rec.data(); p[0]='K'; p[1]='C'; p[2]='O'; p[3]='A'; p[4]=1; p[5]=static_cast<std::uint8_t>(OathKind::Hotp); p[7]=6; p[10]=20; p[14]=1; p[288]='a'; p[544]=1;
	std::uint64_t id=0;
	constexpr bool useCounter=KEYCORE_OATH_HOTP;
	if(!useCounter){
		CHECK(vault.insert(1,rec,id)!=OwnerLogWrite::Saved && !id && store.generation==1);
		p[5]=static_cast<std::uint8_t>(OathKind::Totp); p[8]=30;
		if(!KEYCORE_OATH_TOTP){
			CHECK(vault.insert(1,rec,id)!=OwnerLogWrite::Saved && !id && store.generation==1 && !count);
			std::cout<<"SS44 OATH both disabled / registration denied PASS\n";
			return 0;
		}
	}else if(!KEYCORE_OATH_TOTP){
		p[5]=static_cast<std::uint8_t>(OathKind::Totp); p[8]=30;
		CHECK(vault.insert(1,rec,id)!=OwnerLogWrite::Saved && !id && store.generation==1);
		p[5]=static_cast<std::uint8_t>(OathKind::Hotp); p[8]=0;
	}
	CHECK(vault.insert(1,rec,id)==OwnerLogWrite::Saved && id==1); CHECK(vault.setBinding(2,TargetLayer,3,id)==OwnerLogWrite::Saved);
	ManagerAccess access({true,true,true}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerSecretLifecycle lifecycle(access,owner);
	std::uint64_t ms=100; const auto clock=[&](){ return ms; }; const auto now=[&](){ return static_cast<std::uint32_t>(ms); };
	const auto calculate=[](std::uint8_t hash,const std::uint8_t* seed,std::size_t size,std::uint64_t counter,unsigned digits,std::uint32_t& code){
		return hotp(static_cast<OtpHash>(hash),seed,size,counter,digits,code);
	};
	using Service=OathManagerService<N,2,Store,Dummy,Dummy,decltype(clock),decltype(calculate),Registry>;
	Service service(access,owner,coordinator,lifecycle,store,aead,rng,clock,calculate,registry);
	std::array<Action,KeyCount*Layers> map{}; map[3]=key(4); map[4]=key(5); Master master(map,100,10,30);
	using Runtime=OathUsbRuntime<4,Input,Service,Board>;
	static_assert(!std::is_constructible<Runtime,Input&,Service&,ManagerWriteCoordinator&,Board&,std::uint8_t>::value,"no temporary interface number");
	Board board{ms};
#if SS44_OATH_LAYER_TEST
	constexpr auto a=1u<<5,b=1u<<6;
	Input input(master,board,TargetLayer,a,b);
#else
	Input& input=master;
#endif
	ManagerWriteCoordinator other(access,owner);
	Runtime wrong(input,service,other,board,instance); CHECK(!wrong.bound());
	ManagerOwnerSession another(access); ManagerSecretLifecycle otherLifecycle(access,another);
	Service mixed(access,owner,coordinator,otherLifecycle,store,aead,rng,clock,calculate,registry);
	Runtime untrusted(input,mixed,coordinator,board,instance); CHECK(!untrusted.bound());
	Runtime cycle(input,service,coordinator,board,instance); CHECK(cycle.bound());
	std::size_t row=0; unsigned queued=0,normal=0;
	const auto steps=[&](std::uint32_t bits,unsigned n,bool ack=true){
		while(n--){
			if(ack){ complete(); }
			ms+=5; cycle.beforeScan();
			master.scan(now(),5,[&](std::size_t r){ row=r; },[&](std::size_t col){ return (bits&(1u<<(row*Cols+col)))!=0; },[](std::size_t){}); master.tick(now());
			if(cycle.afterScan()){ ++queued; }
			if(cycle.allowNormalReport()){ CHECK(!cycle.blocked()); while(master.reports().front()){ master.reports().pop(); ++normal; } }
		}
	};
	CHECK(access.select(ManagerMode::Secure,true));
	const auto login=owner.beginLogin(1,ManagerTransport::VerifiedHttps,now());
	CHECK(login && owner.complete(1,login,true,now()) && lifecycle.configureFeature(true,false,{100000,200000}));
	CHECK(lifecycle.unlockFeature(1,now,guard,[](auto&){return true;}));
	const auto bit=1u<<3;
	steps(0,8); CHECK(service.physicalHidAvailable());
#if SS44_OATH_LAYER_TEST
	const auto chord=[&](){ steps(b,3); steps(a|b,3); steps(0,6); };
	const auto dance=[&](){ steps(a,3); steps(0,5); steps(a,3); steps(0,6); };
	const auto denied=[&](){ steps(bit,4); steps(0,20); CHECK(!count && !queued && store.generation==3); };
	CHECK(!input.requestOathCapture(a) && !input.requestOathCapture(ConfigApprovalKeys));
	denied();
	steps(a,3); steps(0,6); denied();
	steps(a|b|bit,3); steps(0,6); denied();
	chord(); board.right=SplitReleaseState::Waiting; steps(0,2); board.right=SplitReleaseState::Released; steps(0,8); denied();
	dance(); board.reserved|=a; steps(0,2); board.reserved&=~a; steps(0,8); denied();
	chord(); ms+=100; steps(0,8); denied();
	dance(); steps(0,600); denied();
	const auto select=[&](bool combo){ if(combo){ chord(); }else{ dance(); } };
#else
	const auto select=[](bool){};
#endif
	if(!useCounter){
		select(true); steps(bit,4); steps(0,30); CHECK(!count && !queued && store.generation==3);
		ms+=5000; const ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true,1};
		CHECK(!service.prepare(peer,{ManagerWriteKind::SynchronizeOtpTime,0,0,61000,10}));
		CHECK(lifecycle.unlockManager(1,now,guard,[](auto&){return true;}));
		CHECK(!mixed.prepare(peer,{ManagerWriteKind::SynchronizeOtpTime,0,0,61000,10}));
		const auto request=service.prepare(peer,{ManagerWriteKind::SynchronizeOtpTime,0,0,61000,10}); CHECK(request);
		ms+=2000; const auto challenge=service.beginReauth(peer,request); CHECK(challenge);
		const auto ticket=coordinator.beginAuthentication(1,peer.transport,challenge,now());
		CHECK(ticket && owner.complete(1,challenge,true,now()) && coordinator.finishAuthentication(ticket,true));
		OathManagerReply reply; CHECK(service.commit(peer,request,reply)==OwnerLogWrite::Saved);
		ms+=5000; steps(0,8);
	}
	select(true); CHECK(!count && !queued); steps(bit,4); steps(0,30);
	CHECK(count==12 && neutral && queued==1 && store.generation==(useCounter?4u:3u) && !waiting && !cycle.blocked());
	std::uint8_t report[29]{}; unsigned reads=0;
	const auto read=[&](std::uint8_t*,std::uint16_t)->std::uint16_t{ ++reads; return 8; };
	CHECK(cycle.getReport(report,sizeof(report),read)==8 && reads==1);
	ms+=5000; steps(0,8); select(false); CHECK(count==12 && queued==1); steps(bit,4); steps(0,4,false);
	CHECK(queued==2 && waiting && !neutral && store.generation==(useCounter?5u:3u) && cycle.blocked());
	CHECK(!cycle.getReport(report,sizeof(report),read) && reads==1);
	// 転送中の保護失効は数字の再送を禁止。残る押下の全解放だけを待つ。
	const auto previous=count; const auto normalBefore=normal;
	board.ready=false; steps(1u<<4,5,false);
	CHECK(count==previous && cycle.blocked() && normal==normalBefore && !lifecycle.featureLease(now()));
	steps(1u<<4,7); CHECK(count==previous+1 && neutral && !cycle.blocked() && normal>normalBefore);
	steps(0,8); board.ready=true; steps(bit,4); steps(0,12);
	CHECK(count==previous+1 && queued==2 && store.generation==(useCounter?5u:3u) && !lifecycle.featureLease(now()));
	mounted=false; tud_umount_cb(); CHECK(!cycle.getReport(report,sizeof(report),read));
	mounted=true; tud_mount_cb(); steps(0,8); CHECK(cycle.getReport(report,sizeof(report),read)==8);
	std::cout<<"SS44 OATH "<<(TargetLayer?"gesture layer ":"direct ")<<(useCounter?"HOTP":"TOTP")<<" physical scan / TinyUSB transfer / trust revocation PASS\n";
}
