#include <bus.hpp>
#include "slave.hpp"
#include "history_approval_store.hpp"
#include "history_compact_runtime.hpp"
#include "history_compact_approval_store.hpp"
#include "manager_presence_history_expansion.hpp"
#include "history_complete_runtime.hpp"
#include <history_configuration_transaction.hpp>
#include <manager_http_configuration.hpp>
#include <manager_history_write.hpp>
#include <manager_http_history.hpp>
#include <manager_http_history_read.hpp>
#include <manager_history_backup_source.hpp>
#include <manager_history_restore_backup_guard.hpp>
#include <manager_history_backup_restore.hpp>
#include <manager_http_history_restore.hpp>
#include <manager_http_history_whole.hpp>
#if defined(KEYCORE_SS44_HISTORY_TEST_MBEDTLS)
#include <manager_history_transfer.hpp>
#include <manager_http_history_grant.hpp>
#include <manager_vault_mbedtls.hpp>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#endif
#include <keycore/manager_http_secure_owner_page.hpp>
#include "../../keycore/platform/rp2040/manager_lwip_page_service.hpp"
#include <keycore/manager_http_basic_configuration_page.hpp>
#include <keycore/manager_usb_http.hpp>
#include <manager_http_settings_service.hpp>
#include "default_keymap.hpp"
#include <history_compact_reserved_service.hpp>
#include <history_compact_import.hpp>
#include <history_backup_entry.hpp>
#include <history_rp2040_layout.hpp>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
using namespace keycore;
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
#include "../../tests/split_test_wire.hpp"
struct Port {
	Rp2040LayoutEvidence e{0x200000,0x10000000,0x100f3000,0x100f4000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000};
	std::vector<std::uint8_t> data=std::vector<std::uint8_t>(0x200000,0xff);
	bool active=false,boot=false,busy=false,failLeave=false,core0=true;
	std::size_t failRead=0,lastOffset=0,lastSize=0;
	unsigned entries=0,leaves=0,operations=0,leaseOps=0;
	std::array<unsigned,10> erases{};
	bool onCore0() const{ return core0; }
	FlashEnter enter(){ CHECK(!active && !boot); if(busy){ return FlashEnter::Busy; } active=true; leaseOps=0; ++entries; return FlashEnter::Acquired; }
	bool leave(){ CHECK(active && leaseOps<=1); active=false; ++leaves; return !failLeave; }
	std::size_t capacity(){ return e.capacity; }
	bool layouts(FlashLayout& old,FlashLayout& next){ return (active || boot) && rp2040History48Layout(e,old,next); }
	bool read(std::size_t off,std::uint8_t* out,std::size_t n){ CHECK((active || boot) && off>=0xf4000 && off+n<=0x100000 && n<=4096-off%4096); if(failRead && off<=failRead && failRead-off<n){ return false; } std::copy_n(data.begin()+off,n,out); return true; }
	bool erase(std::size_t off,std::size_t n){ CHECK(active && ++leaseOps==1 && n==4096 && off>=0xf4000 && off+n<=0xfe000); ++operations; lastOffset=off; lastSize=n; ++erases[(off-0xf4000)/4096]; std::fill_n(data.begin()+off,n,0xff); return true; }
	bool program(std::size_t off,const std::uint8_t* in,std::size_t n){ CHECK(active && ++leaseOps==1 && n==256 && off>=0xf4000 && off+n<=0xfe000); ++operations; lastOffset=off; lastSize=n; for(std::size_t i=0;i<n;++i){ CHECK((data[off+i]&in[i])==in[i]); data[off+i]&=in[i]; } return true; }
};
using Runtime=HistoryCompactRuntime;
using Codec=Runtime::Codec;
using Service=HistoryCompactReservedService<Codec,256,4096,Port>;
using R=HistoryStoreResult;
using S=CompactHistorySource;
constexpr HistoryCapacityGeometry Geometry{HistoryRuntime::Codec::ImageBytes,64,32,256,4096,40960};
constexpr std::uint64_t Reserved=(1ull<<20)|ConfigEntryKeys|ConfigApprovalKeys;
struct Fixture {
	Keymap actions=defaultKeymap(); DynamicKeymap map{actions.data(),KeyCount,Layers}; Master master{actions,175,10,60};
	Runtime runtime{master,map}; Codec codec{map,Reserved}; Service service;
	Codec::Payload current{},candidate{}; Codec::View view{}; Runtime::Workspace saved{},compare{}; InputExtensionsConfig scratch{};
	explicit Fixture(Port& port):service(port,codec,BoardId,Geometry){}
	void scan(std::uint32_t now){ master.scan(now,5,[](std::size_t){},[](std::size_t){return false;},[](std::size_t){}); }
	const Codec::Entry& active() const{ for(std::size_t i=0;i<view.count;++i){ if(view.entries[i].info.active){ return view.entries[i]; } } std::abort(); }
	S boot(Port& p){ p.boot=true; const auto source=service.bootLoad(current,scratch,view); p.boot=false; if(source!=S::Invalid){ CHECK(runtime.restoreAtBoot(active(),Reserved,scratch)); } return source; }
	void finish(){ for(unsigned i=0;i<110 && service.pending();++i){ service.advance([](){return true;}); } CHECK(service.state()==R::Saved); }
};
void seedLegacy(Port& port){
	// 既存のSS44製品保存実装が書いたKCH v1を新処理で読む。
	Keymap actions=defaultKeymap(); DynamicKeymap map(actions.data(),KeyCount,Layers); Master master(actions,175,10,60);
	HistoryApprovalStore<Master,Port> store(master,map,port);
	port.boot=true; CHECK(store.restoreAtBoot()); port.boot=false;
	CHECK(map.set(0,22,key(4)));
	CHECK(store.beginStagedSave(map,true,true,[](){return true;})==StagedStoreResult::Pending);
	auto r=StagedStoreResult::Pending; for(unsigned i=0;i<110 && r==StagedStoreResult::Pending;++i){ r=store.advanceStagedSave(map,[](){return true;}); } CHECK(r==StagedStoreResult::Saved);
}
void testPort(){
	Port p; seedLegacy(p); const auto seeded=p.data; auto yes=[](){return true;}; auto no=[](){return false;};
	{
		Fixture f(p); CHECK(f.boot(p)==S::LegacyV1 && f.view.revision==1 && f.actions[22].usage==4);
		CHECK(f.service.read(f.current,f.scratch,f.view,no)==S::Invalid && !f.view.count);
		unsigned reads=0; CHECK(f.service.read(f.current,f.scratch,f.view,[&](){return ++reads<3;})==S::Invalid && !f.view.count && std::all_of(f.current.begin(),f.current.end(),[](std::uint8_t b){return b==0;}));
		CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::LegacyV1);
		const auto ops=p.operations;
		CHECK(f.service.beginMigration(f.current,f.scratch,1,false,yes)==R::Denied && p.operations==ops);
		CHECK(f.service.beginMigration(f.current,f.scratch,1,true,yes)==R::Pending && p.operations==ops);
		CHECK(f.service.advance(yes)==R::Pending && p.operations==ops+1); p.busy=true;
		CHECK(f.service.advance(yes)==R::StorageError && !f.service.pending()); p.busy=false;
		CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::LegacyV1 && f.view.revision==1);
		CHECK(f.service.beginMigration(f.current,f.scratch,1,true,yes)==R::Pending); f.finish();
		CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::CompactV2 && f.view.revision==2 && f.runtime.matches(f.active(),f.compare,Reserved));
		f.scan(0); f.scan(5); InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={30,2,0,1000}; c.overrideCount=1; c.overrides[0]={4,2,0,2,8,0,1};
		CHECK(f.master.applyInputExtensions(c,Reserved,5,true,true)); Runtime::Entry next{}; CHECK(f.runtime.capture(f.saved,Reserved,next) && next.extensionsSize);
		CHECK(f.service.beginActiveSave(f.current,f.candidate,f.scratch,next,2,yes)==R::Pending); f.finish();
		CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::CompactV2 && f.view.revision==3 && f.view.count==2 && f.runtime.matches(f.active(),f.compare,Reserved));
		CHECK(std::equal(seeded.begin(),seeded.begin()+0xf4000,p.data.begin()) && std::equal(seeded.begin()+0xfe000,seeded.end(),p.data.begin()+0xfe000));
	}
	Fixture reboot(p); CHECK(reboot.boot(p)==S::CompactV2 && reboot.view.revision==3 && reboot.runtime.matches(reboot.active(),reboot.compare,Reserved));
	reboot.master.remote({30,true,6}); reboot.master.remote({30,false,7}); reboot.master.remote({22,true,8}); CHECK(reboot.master.report().keys[0]==8); reboot.master.remote({22,false,9});
	const auto ops=p.operations; p.core0=false; CHECK(reboot.service.read(reboot.current,reboot.scratch,reboot.view,yes)==S::Invalid); p.core0=true;
	HistoryEditRequest r{}; r.id=1; r.nameLength=1; r.name[0]='X';
	CHECK(reboot.service.beginEdit(reboot.current,reboot.candidate,reboot.scratch,r,3,true,yes)==R::Pending && p.operations==ops);
	p.failLeave=true; CHECK(reboot.service.advance(yes)==R::StorageError && reboot.service.faulted()); p.failLeave=false;
	CHECK(reboot.service.read(reboot.current,reboot.scratch,reboot.view,yes)==S::Invalid && reboot.service.beginMigration(reboot.current,reboot.scratch,3,true,yes)==R::StorageError);
	Fixture fresh(p); CHECK(fresh.boot(p)==S::CompactV2 && fresh.view.revision==3);
	p.e.reservedStart+=4096; CHECK(fresh.service.read(fresh.current,fresh.scratch,fresh.view,yes)==S::Invalid); CHECK(p.entries==p.leaves && !p.active);
}
void testCommitLeaveFailure(){
	Port p; seedLegacy(p); Fixture f(p); CHECK(f.boot(p)==S::LegacyV1); auto yes=[](){return true;};
	CHECK(f.service.beginMigration(f.current,f.scratch,1,true,yes)==R::Pending);
	for(unsigned i=0;i<104;++i){ CHECK(f.service.advance(yes)==R::Pending); }
	// マーカー確定後に排他解除が失敗する場合はSavedを通知しない。
	p.failLeave=true; CHECK(f.service.advance(yes)==R::CommitUncertain && f.service.faulted()); p.failLeave=false;
	CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::Invalid && f.service.beginMigration(f.current,f.scratch,1,true,yes)==R::CommitUncertain);
	Fixture reboot(p); CHECK(reboot.boot(p)==S::CompactV2 && reboot.view.revision==2 && p.entries==p.leaves);
}
void testDowngrade(){
	Port p; seedLegacy(p); auto yes=[](){return true;};
	{
		Fixture f(p); CHECK(f.boot(p)==S::LegacyV1); CHECK(f.service.beginMigration(f.current,f.scratch,1,true,yes)==R::Pending); f.finish();
		const auto ops=p.operations;
		CHECK(f.service.beginDowngrade(f.current,f.scratch,2,false,yes)==R::Denied && p.operations==ops);
		CHECK(f.service.beginDowngrade(f.current,f.scratch,1,true,yes)==R::Conflict && p.operations==ops);
		CHECK(f.service.beginDowngrade(f.current,f.scratch,2,true,yes)==R::Pending && p.operations==ops); f.finish();
		CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::LegacyV1 && f.view.revision==3);
	}
	// 旧製品実装が復帰後のKCH v1を読み書きできることを確認する。
	{
		Keymap actions=defaultKeymap(); DynamicKeymap map(actions.data(),KeyCount,Layers); Master master(actions,175,10,60);
		HistoryApprovalStore<Master,Port> store(master,map,p); p.boot=true; CHECK(store.restoreAtBoot()); p.boot=false;
		CHECK(actions[22].usage==4 && map.set(0,22,key(9)));
		CHECK(store.beginStagedSave(map,true,true,yes)==StagedStoreResult::Pending);
		auto r=StagedStoreResult::Pending; for(unsigned i=0;i<110 && r==StagedStoreResult::Pending;++i){ r=store.advanceStagedSave(map,yes); } CHECK(r==StagedStoreResult::Saved);
	}
	{
		Fixture f(p); CHECK(f.boot(p)==S::LegacyV1 && f.view.revision==4 && f.view.count==2 && f.actions[22].usage==9);
		CHECK(f.service.beginMigration(f.current,f.scratch,4,true,yes)==R::Pending); f.finish();
	}
	// 新形式のまま旧製品に戻した場合、旧製品は書込みを拒否する。
	{
		Keymap actions=defaultKeymap(); DynamicKeymap map(actions.data(),KeyCount,Layers); Master master(actions,175,10,60);
		HistoryApprovalStore<Master,Port> store(master,map,p); p.boot=true; CHECK(!store.restoreAtBoot() && !store.ready()); p.boot=false;
		const auto ops=p.operations; CHECK(store.beginStagedSave(map,true,true,yes)==StagedStoreResult::Denied && p.operations==ops);
	}
	Fixture reboot(p); CHECK(reboot.boot(p)==S::CompactV2 && reboot.view.revision==5 && reboot.actions[22].usage==9);
}
// 旧8KiBの正常なジャーナルを模擬Flashに作る。新サービスからは書込みできない領域とする。
void seedOld8(Port& p){
	using Old=StorageJournal<Codec::KeymapSize,256>;
	struct Backend {
		Port& p;
		std::size_t address(unsigned s,std::size_t off){ return 0xfe000+s*4096+off; }
		bool read(unsigned s,std::size_t off,std::uint8_t* out,std::size_t n){ std::copy_n(p.data.begin()+address(s,off),n,out); return true; }
		bool erase(unsigned s){ std::fill_n(p.data.begin()+address(s,0),4096,0xff); return true; }
		bool program(unsigned s,std::size_t off,const std::uint8_t* in,std::size_t n){ std::copy_n(in,n,p.data.begin()+address(s,off)); return true; }
	} backend{p};
	Keymap actions=defaultKeymap(); DynamicKeymap map(actions.data(),KeyCount,Layers); CHECK(map.set(0,22,key(9)));
	Old journal; Old::Payload keys{}; CHECK(saveKeymap(map,BoardId,keys.data(),keys.size()) && journal.save(backend,keys));
}
void testInitialize(){
	auto yes=[](){return true;}; auto no=[](){return false;};
	for(bool old:{false,true}){
		Port p; if(old){ seedOld8(p); } const auto before=p.data;
		Fixture f(p); const auto expected=old?S::Legacy8KiB:S::Empty;
		p.boot=true; CHECK(f.service.bootProbe(f.current,f.scratch,f.view,{3,3})==expected); p.boot=false;
		CHECK(p.data==before && p.operations==0);
		if(old){ CHECK(f.view.revision==1 && f.view.count==1 && f.runtime.restoreAtBoot(f.active(),Reserved,f.scratch) && f.actions[22].usage==9); }
		else{ CHECK(!f.view.count && !f.view.revision); }
		Runtime::Entry initial{}; CHECK(f.runtime.capture(f.saved,Reserved,initial)); const auto* next=old?nullptr:&initial;
		CHECK(f.service.beginInitialize(f.current,f.scratch,{3,3},expected,next,false,yes)==R::Denied);
		CHECK(f.service.beginInitialize(f.current,f.scratch,{3,3},expected,next,true,no)==R::Denied);
		CHECK(f.service.beginInitialize(f.current,f.scratch,{3,3},old?S::Empty:S::Legacy8KiB,old?&initial:nullptr,true,yes)==R::Conflict);
		CHECK(f.service.beginInitialize(f.current,f.scratch,{3,3},expected,next,true,yes)==R::Pending && p.data==before);
		CHECK(f.service.advance(yes)==R::Pending); CHECK(f.service.advance(no)==R::Aborted);
		// 未コミットの本体が残っても、旧8KiBまたは空状態を再判定できる。
		p.data[0xf4000]=0; p.boot=true; CHECK(f.service.bootProbe(f.current,f.scratch,f.view,{3,3})==expected); p.boot=false;
		CHECK(f.service.beginInitialize(f.current,f.scratch,{3,3},expected,next,true,yes)==R::Pending); f.finish();
		CHECK(std::equal(before.begin()+0xfe000,before.end(),p.data.begin()+0xfe000));
		Fixture reboot(p); CHECK(reboot.boot(p)==S::CompactV2 && reboot.view.revision==1 && reboot.view.count==1 && reboot.runtime.matches(reboot.active(),reboot.compare,Reserved));
		if(old){ CHECK(reboot.actions[22].usage==9); }
		CHECK(reboot.service.beginInitialize(reboot.current,reboot.scratch,{3,3},expected,next,true,yes)==R::Conflict);
	}
	// コミット痕跡の破損、旧画像CRC破損、読取りエラーでは初期化を拒否する。
	for(unsigned fault=0;fault<4;++fault){
		Port p; seedOld8(p);
		if(fault==0){ p.data[0xf4000+20224]=0; }
		if(fault==1){ p.data[0xfe000+8]^=1; }
		if(fault==2){ p.failRead=0xf4000; }
		if(fault==3){ p.failRead=0xfe000; }
		Fixture f(p); p.boot=true; CHECK(f.service.bootProbe(f.current,f.scratch,f.view,{3,3})==S::Invalid && !f.view.count); p.boot=false;
		Runtime::Entry initial{}; CHECK(f.runtime.capture(f.saved,Reserved,initial)); const auto before=p.data;
		CHECK(f.service.beginInitialize(f.current,f.scratch,{3,3},S::Empty,&initial,true,yes)==R::StorageError && p.data==before && !p.operations);
	}
}
using Approval=HistoryCompactApprovalStore<Master,Port>;
struct ApprovalFixture {
	Keymap actions=defaultKeymap(); DynamicKeymap map{actions.data(),KeyCount,Layers}; Master master{actions,175,10,60}; Approval store;
	explicit ApprovalFixture(Port& p,std::uint64_t reserved=Reserved):store(master,map,p,reserved){}
	bool boot(Port& p,std::uint64_t device=BoardId){ p.boot=true; const bool result=store.restoreAtBoot(device); p.boot=false; return result; }
	void scan(std::uint32_t now){ master.scan(now,5,[](std::size_t){},[](std::size_t){return false;},[](std::size_t){}); }
	R finish(bool allowApply=true){ auto yes=[](){return true;}; for(unsigned i=0;i<110 && store.pending();++i){ store.advance(yes,[&](){return HistoryApplyEvidence{5,allowApply,true};}); } return store.state(); }
};
// 実Coordinator・履歴・Policyの結合。保護ログと認証器だけを模擬する。
struct ExpansionPolicy {
	FidoPresenceConfig current{};
	OwnerLogWrite result=OwnerLogWrite::Saved;
	unsigned writes=0;
	bool faulted(){ return false; }
	template<class Guard> bool load(FidoPresenceConfig& out,std::uint32_t setting,Guard guard){
		if(!guard() || !current.valid(setting)){ return false; } out=current; return true;
	}
	template<class Guard> OwnerLogWrite replace(const FidoPresenceConfig& old,const FidoPresenceConfig& next,std::uint32_t keys,Guard guard){
		FidoPresenceRecord a{},b{};
		CHECK(guard() && encodeFidoPresence(a,old,keys) && encodeFidoPresence(b,current,keys) && a==b && next.valid(keys)); ++writes;
		if(result==OwnerLogWrite::Saved){ current=next; } return result;
	}
};
struct ExpansionPort {
	Approval& history; bool stopped=false,trust=true,boot=true; std::uint32_t now=100;
	explicit ExpansionPort(Approval& h):history(h){}
	bool secureReady(){ return trust && !stopped && !boot; }
	bool idle(std::uint32_t){ return true; }
	std::uint32_t settingKeys(){ return ConfigApprovalKeys; }
	bool bootPermitted(){ return boot; }
	void stopPresence(){ stopped=true; }
	std::uint32_t clock(){ return now; }
	static bool supported(const FidoPresenceConfig& p){ return p.valid(ConfigApprovalKeys); }
	bool supportsAfterRestart(const FidoPresenceConfig& p){ return supported(p); }
	bool configureAtBoot(const FidoPresenceConfig& p){
		if(!stopped || !history.usesReservation(FidoCaptureMask|p.mask())){ return false; } stopped=false; return true;
	}
};
void testReservationExpansion(){
	auto yes=[](){return true;};
	const auto https=ManagerTransport::VerifiedHttps;
	const auto policy=[](unsigned key){ return FidoPresenceConfig{{PresenceMode::Key,1u<<key,0},FidoInputPolicy::Suppress,FidoNoticeStyle::Mono}; };
	using Binding=ManagerProtectedPresence<ExpansionPolicy,ExpansionPort>;
	for(bool uncertain:{false,true}){
		Port p; ApprovalFixture f(p); CHECK(f.boot(p)); f.scan(0); f.scan(5);
		InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={2,2,0,1000};
		CHECK(f.master.applyInputExtensions(c,Reserved,5,true,true) && f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved);
		// 最初の画像のみにキー2のトリガーを残す。現用だけの検査では衝突を見落とす。
		CHECK(f.master.applyInputExtensions({},Reserved,5,true,true) && f.store.beginSave(1,true,yes)==R::Pending && f.finish()==R::Saved);
		const auto before=p.data;
		ExpansionPolicy store; ExpansionPort port(f.store); ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
		Binding binding(access,owner,coordinator,store,port,ExpansionPort::supported,ExpansionPort::supported);
		CHECK(binding.restoreWithHistoryAtBoot(f.store)); port.boot=false;
		Binding::Expansion<Approval> migration(binding,f.store,BoardId);
		auto prepare=[&](){ return migration.prepare(19,https,policy(3),2); };
		CHECK(!prepare()); CHECK(access.select(ManagerMode::Secure,true));
		const auto login=owner.beginLogin(19,https,100); CHECK(login && owner.complete(19,login,true,100));
		CHECK(!migration.prepare(19,ManagerTransport::Http,policy(3),2));
		CHECK(!migration.prepare(19,https,policy(3),1));
		CHECK(!migration.prepare(19,https,policy(2),2));
		CHECK(!migration.prepare(19,https,policy(18),2));
		CHECK(!migration.prepare(19,https,policy(20),2));
		std::uint64_t event=0;
		auto grant=[&](std::uint64_t id,bool physical){
			CHECK(id && !migration.beginReauth(18,id));
			const auto attempt=migration.beginReauth(19,id);
			const auto auth=coordinator.beginAuthentication(19,https,attempt,100);
			CHECK(attempt && auth && owner.complete(19,attempt,true,100) && coordinator.finishAuthentication(auth,true));
			if(physical){
				const auto target=coordinator.physicalTarget(100);
				CHECK(target.target==id && coordinator.physicalFor(target,++event,100));
			}
		};
		auto id=prepare(); grant(id,false); CHECK(!migration.commit(19,id,https,true));
		id=prepare(); grant(id,true); CHECK(!migration.commit(19,id,https,false));
		id=prepare(); grant(id,true); port.trust=false; migration.poll(); port.trust=true;
		CHECK(!migration.commit(19,id,https,true) && !store.writes && f.store.ready());
		id=prepare(); grant(id,true); const auto previous=f.actions[3];
		CHECK(f.map.set(0,3,key(28)) && !migration.commit(19,id,https,true) && f.store.ready() && !store.writes);
		CHECK(f.map.set(0,3,previous));
		id=prepare(); grant(id,true); CHECK(f.store.beginSave(2,true,yes)==R::Conflict);
		CHECK(!migration.commit(20,id,https,true) && !migration.commit(19,id+1,https,true));
		if(uncertain){ store.result=OwnerLogWrite::Uncertain; }
		CHECK(migration.commit(19,id,https,true)==!uncertain);
		CHECK(store.writes==1 && port.stopped && !binding.ready() && !f.store.ready() && access.mode()==ManagerMode::Restricted);
		CHECK(!migration.commit(19,id,https,true) && p.data==before && f.store.beginSave(2,true,yes)==R::Denied);
		const auto effective=FidoCaptureMask|store.current.mask();
		ApprovalFixture reboot(p,effective); CHECK(reboot.boot(p) && reboot.store.revision()==2 && p.data==before);
		ExpansionPort restart(reboot.store);
		Binding restored(access,owner,coordinator,store,restart,ExpansionPort::supported,ExpansionPort::supported);
		CHECK(restored.restoreWithHistoryAtBoot(reboot.store) && !restart.stopped);
		ApprovalFixture wrongMask(p,effective|(1u<<8)); CHECK(wrongMask.boot(p));
		ExpansionPort wrongPort(wrongMask.store);
		Binding wrong(access,owner,coordinator,store,wrongPort,ExpansionPort::supported,ExpansionPort::supported);
		CHECK(!wrong.restoreWithHistoryAtBoot(wrongMask.store) && wrongPort.stopped && wrong.faulted());
		CHECK(reboot.store.usesReservation(Reserved|(1u<<3))==!uncertain);
	}
}
void testApprovalStore(){
	Port p; auto yes=[](){return true;}; auto no=[](){return false;};
	{
		ApprovalFixture f(p); CHECK(f.boot(p) && f.store.source()==S::Empty && !f.store.revision()); CHECK(!f.boot(p));
		CHECK(f.map.set(0,22,key(4))); CHECK(f.store.beginSave(0,false,yes)==R::Denied); CHECK(f.store.beginSave(0,true,yes)==R::Pending);
		// 保存予約後にRAMを書き換えた場合、最初の消去も行わない。
		CHECK(f.map.set(0,22,key(5))); CHECK(f.finish()==R::Aborted && p.operations==0 && !f.store.revision());
		CHECK(f.map.set(0,22,key(4))); CHECK(f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved && f.store.revision()==1);
		CHECK(f.store.beginSave(1,true,yes)==R::Unchanged);
		f.scan(0); f.scan(5); InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={30,2,0,1000}; c.tappingTerm=240; c.debounceMs=5; c.tapOnPress=true;
		CHECK(f.master.applyInputExtensions(c,Reserved,5,true,true) && f.map.set(0,22,key(9)));
		CHECK(f.store.beginSave(1,true,yes)==R::Pending && f.finish()==R::Saved && f.store.revision()==2);
		HistoryEditRequest restore{}; restore.kind=HistoryEditKind::RestoreHistory; restore.id=2;
		CHECK(f.map.set(0,22,key(10))); CHECK(f.store.beginEdit(2,restore,true,yes)==R::Conflict); CHECK(f.map.set(0,22,key(9)));
		CHECK(f.store.beginEdit(2,restore,true,no)==R::Denied);
		CHECK(f.store.beginEdit(2,restore,true,yes)==R::Pending && f.finish()==R::Saved && f.store.revision()==3 && f.actions[22].usage==4);
		f.master.captureInputExtensions(c); CHECK(!c.triggerCount && !c.tappingTerm && !c.debounceMs && !c.tapOnPress);
		// 確定後にRAM適用条件が失効した場合、古いRAMからの追加保存を拒否する。
		restore.id=3; CHECK(f.store.beginEdit(3,restore,true,yes)==R::Pending && f.finish(false)==R::CommitUncertain && !f.store.ready() && f.actions[22].usage==4);
		CHECK(f.store.beginSave(3,true,yes)==R::CommitUncertain);
	}
	ApprovalFixture reboot(p); CHECK(reboot.boot(p) && reboot.store.revision()==4 && reboot.actions[22].usage==9);
	InputExtensionsConfig c; reboot.master.captureInputExtensions(c); CHECK(c.triggerCount==1 && c.tappingTerm==240 && c.debounceMs==5 && c.tapOnPress);
	CHECK(reboot.store.beginDowngrade(4,true,yes)==R::Conflict);
	for(bool old:{false,true}){
		Port legacy; if(old){ seedOld8(legacy); }else{ seedLegacy(legacy); }
		ApprovalFixture f(legacy); CHECK(f.boot(legacy) && f.store.source()==(old?S::Legacy8KiB:S::LegacyV1));
		CHECK(f.store.beginSave(1,true,yes)==R::Conflict);
		const auto usage=f.actions[22].usage; CHECK(f.map.set(0,22,key(10))); const auto ops=legacy.operations;
		CHECK(f.store.beginMigration(1,true,yes)==R::Conflict && legacy.operations==ops);
		CHECK(f.map.set(0,22,key(usage))); CHECK(f.store.beginMigration(1,true,yes)==R::Pending && f.finish()==R::Saved);
		CHECK(f.store.source()==S::CompactV2 && f.store.revision()==(old?1:2));
	}
}
// 履歴満杯時は自動削除せず、確定RAMへの復帰と明示削除を経て再保存する。
void testFullHistorySave(){
	using H=ManagerHttpStatus; auto yes=[](){return true;}; auto clock=[](){return 5u;}; auto evidence=[](){return HistoryApplyEvidence{5,true,true};};
	Port p; ApprovalFixture f(p); CHECK(f.boot(p)); f.scan(0); f.scan(5);
	ManagerAccess access({true,false,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); CHECK(access.select(ManagerMode::Basic,true));
	ManagerHistoryWrite<Approval> writer(f.store,access,coordinator,BoardId); ManagerHttpHistory<Approval> api(writer,access,owner);
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true,1}; std::array<std::uint8_t,8> id{}; Approval::SaveImage out{},saveImage{}; std::size_t n=0; unsigned physical=0;
	auto call=[&](const char* path,const std::uint8_t* bytes,std::size_t size){ ++peer.connection; return api.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(bytes),size}},peer,clock,yes,out.data(),out.size(),n); };
	auto reserve=[&](const char* path,const std::uint8_t* bytes,std::size_t size){ CHECK(call(path,bytes,size)==H::Ok && n==8); std::copy_n(out.begin(),8,id.begin()); CHECK(api.permit(peer,5)); api.responseComplete(peer.connection,true,5); };
	auto finish=[&](unsigned result){ const auto ops=p.operations; CHECK(coordinator.physical(++physical,5)); CHECK(call("/api/v1/history-commit",id.data(),id.size())==H::Ok && n==1 && out[0]==1); api.advance(clock,yes,evidence); CHECK(p.operations==ops); CHECK(api.responseComplete(peer.connection,true,5)); for(unsigned i=0;i<110;++i){ api.advance(clock,yes,evidence); } CHECK(call("/api/v1/history-status",id.data(),id.size())==H::Ok && n==1 && out[0]==result && !writer.pending() && !coordinator.writeActive()); };
	auto save=[&](std::uint8_t usage,unsigned result){ CHECK(f.map.set(0,22,key(usage))); CHECK(f.store.captureManagerSave(saveImage)); reserve("/api/v1/history-save-prepare-edit",saveImage.data(),saveImage.size()); finish(result); };
	auto edit=[&](HistoryEditKind kind,std::uint32_t target,bool protect=false){ std::array<std::uint8_t,48> body{}; imageWrite32(body.data(),f.store.revision()); body[4]=static_cast<std::uint8_t>(kind); body[6]=protect; imageWrite32(body.data()+8,target); return body; };
	for(std::uint8_t usage=4;usage<=7;++usage){ save(usage,2); }
	auto body=edit(HistoryEditKind::SetProtection,2,true); reserve("/api/v1/history-prepare",body.data(),body.size()); finish(2);
	ConfigPacket d{}; f.store.diagnostic(d); CHECK(d[5]==3 && d[7]==3 && d[8]==1 && f.store.revision()==5);
	const auto before=p.data; const auto ops=p.operations; save(7,3); save(8,9); CHECK(p.data==before && p.operations==ops && f.store.revision()==5);
	body=edit(HistoryEditKind::Remove,3); CHECK(call("/api/v1/history-prepare",body.data(),body.size())==H::Denied && !n && !writer.pending());
	CHECK(f.map.set(0,22,key(7))); body=edit(HistoryEditKind::Remove,2); CHECK(call("/api/v1/history-prepare",body.data(),body.size())==H::Conflict && !n && !writer.pending());
	body=edit(HistoryEditKind::Remove,1); CHECK(call("/api/v1/history-prepare",body.data(),body.size())==H::Conflict && !n && !writer.pending() && p.data==before && p.operations==ops);
	body=edit(HistoryEditKind::Remove,3); reserve("/api/v1/history-prepare",body.data(),body.size()); finish(2); CHECK(f.store.revision()==6);
	save(8,2); ApprovalFixture reboot(p); CHECK(reboot.boot(p) && reboot.store.revision()==7 && reboot.actions[22].usage==8);
	reboot.store.diagnostic(d); CHECK(d[7]==3 && d[8]==1);
	const std::array<std::uint32_t,4> ids{{1,2,4,7}}; const std::array<unsigned,4> flags{{3,4,0,0}};
	for(std::size_t i=0;i<ids.size();++i){ ConfigPacket request{},response{}; imageWrite32(request.data()+4,7); request[8]=static_cast<std::uint8_t>(i); CHECK(reboot.store.entryDiagnostic(request,response)==0 && imageRead32(response.data()+10)==ids[i] && response[14]==flags[i]); }
}
void testManagerSaveImage(){
	Port p; ApprovalFixture f(p); CHECK(f.boot(p)); auto yes=[](){return true;}; using Result=StagedStoreResult;
	Approval::SaveImage image{}; CHECK(f.store.captureManagerSave(image) && image.size()==3072 && image[4]==2 && f.store.matchesManagerSave(image));
	for(auto pos:{0u,4u,5u,8u,12u,16u,20u,24u,920u,3071u}){ auto bad=image; bad[pos]^=0xff; CHECK(!f.store.matchesManagerSave(bad)); }
	f.scan(0); f.scan(5); InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={30,2,0,1000};
	CHECK(f.master.applyInputExtensions(c,Reserved,5,true,true) && !f.store.matchesManagerSave(image));
	CHECK(f.store.beginManagerSave(image,yes)==Result::Conflict && !p.operations);
	CHECK(f.store.captureManagerSave(image) && imageRead32(image.data()+16)==32 && f.store.matchesManagerSave(image));
	auto bad=image; bad[24+896+16+20]^=1; CHECK(!f.store.matchesManagerSave(bad));
	CHECK(f.store.beginManagerSave(image,yes)==Result::Pending);
	CHECK(f.store.advanceManagerSave(bad,yes)==Result::Aborted && !p.operations);
	CHECK(f.store.beginManagerSave(image,yes)==Result::Pending);
	for(unsigned i=0;i<110 && f.store.stagedPending();++i){ f.store.advanceManagerSave(image,yes); }
	CHECK(f.store.stagedState()==Result::Saved && f.store.revision()==1 && f.store.matchesManagerSave(image));
	ApprovalFixture reboot(p); CHECK(reboot.boot(p) && reboot.store.matchesManagerSave(image));
}
void testCompleteTransaction(){
	Port p; ApprovalFixture f(p); CHECK(f.boot(p)); HistoryCompleteRuntime::Legacy scratch{};
	HistoryCompleteRuntime runtime(f.master,f.map,scratch,Reserved); HistoryConfigurationTransaction<HistoryCompleteRuntime> tx(runtime,BoardId,30000);
	using T=TransactionResult; HistoryCompleteRuntime::Image baseline{},candidate{},actual{};
	CHECK(runtime.capture(scratch,baseline) && runtime.valid(baseline));
	f.scan(0); f.scan(5); InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={30,2,0,1000}; c.overrideCount=1; c.overrides[0]={4,2,0,2,8,0,1};
	CHECK(f.master.applyInputExtensions(c,Reserved,5,true,true) && f.map.set(0,22,key(4)) && runtime.capture(scratch,candidate));
	CHECK(runtime.apply(baseline,5,true,true) && runtime.matchesCaptured(baseline));
	CHECK(tx.begin(BoardId,candidate.size(),1,5,true,true,scratch)==T::Ok && tx.matchesBaseline(baseline.data(),baseline.size()));
	CHECK(tx.append(0,candidate.data(),1024,1,5,true,true)==T::Ok);
	CHECK(tx.append(1024,candidate.data()+1024,candidate.size()-1024,1,5,true,true)==T::Ok && tx.readyToCommit());
	// 通常Tap/Hold時間だけの基準変更でも、承認済み候補の適用を拒否する。
	InputExtensionsConfig timingOnly; timingOnly.debounceMs=5; CHECK(f.master.applyInputExtensions(timingOnly,Reserved,5,true,true)); CHECK(tx.commit(1,5,true,true)==T::Conflict && !tx.active());
	CHECK(runtime.apply(baseline,5,true,true));
	CHECK(tx.begin(BoardId,candidate.size(),2,5,true,true,scratch)==T::Ok && tx.append(0,candidate.data(),candidate.size(),2,5,true,true)==T::Ok);
	CHECK(tx.commit(3,5,true,true)==T::Denied && !tx.active() && runtime.matchesCaptured(baseline));
	CHECK(tx.begin(BoardId,candidate.size(),4,5,true,true,scratch)==T::Ok && tx.append(0,candidate.data(),candidate.size(),4,5,true,true)==T::Ok);
	CHECK(tx.commit(4,5,true,true)==T::Ok && !tx.active() && tx.read(scratch,actual.data(),actual.size()) && actual==candidate && !p.operations);
	f.master.remote({30,true,6}); f.master.remote({30,false,7}); f.master.remote({22,true,8}); CHECK(f.master.report().keys[0]==8); f.master.remote({22,false,9});
}
void testSplitHttp(){
	Port p; ApprovalFixture f(p); CHECK(f.boot(p)); HistoryCompleteRuntime::Legacy scratch{};
	HistoryCompleteRuntime runtime(f.master,f.map,scratch,Reserved);
	ManagerAccess access({true,false,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	CHECK(access.select(ManagerMode::Basic,true)); ManagerHttpConfiguration<HistoryCompleteRuntime> api(runtime,scratch,BoardId,access,coordinator);
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true,1}; using H=ManagerHttpStatus;
	HistoryCompleteRuntime::Image base{},candidate{},out{}; std::size_t written=0; std::uint32_t now=5;
	CHECK(runtime.capture(scratch,base)); f.scan(0); f.scan(5); CHECK(f.map.set(0,22,key(4)) && runtime.capture(scratch,candidate) && runtime.apply(base,5,true,true));
	std::array<std::uint8_t,8> token{}; std::array<std::uint8_t,3080> body{};
	auto call=[&](const char* path,const std::uint8_t* data,std::size_t size){
		const ManagerHttpRequest req{true,{path,std::strlen(path)},{reinterpret_cast<const char*>(data),size}};
		return api.dispatch(req,peer,now,true,out.data(),out.size(),written);
	};
	auto begin=[&](){ ++peer.connection; CHECK(call("/api/v1/configuration-prepare-base",base.data(),base.size())==H::Ok && written==8); std::copy_n(out.begin(),8,token.begin()); std::copy(token.begin(),token.end(),body.begin()); std::copy(candidate.begin(),candidate.end(),body.begin()+8); CHECK(!coordinator.physicalTarget(now).target); };
	auto upload=[&](){ ++peer.connection; const auto status=call("/api/v1/configuration-prepare-candidate",body.data(),body.size()); if(status==H::Ok){ CHECK(written==8); std::copy_n(out.begin(),8,token.begin()); } return status; };
	// 保存予約の配送状態に応じて、現用RAMの読戻しを許可する。
	{
		ManagerHistoryWrite<Approval> writer(f.store,access,coordinator,BoardId); ManagerHttpHistory<Approval> history(writer,access,owner);
		Approval::SaveImage image{}; CHECK(f.store.captureManagerSave(image) && image==base);
		auto reserveSave=[&](){ ++peer.connection; CHECK(history.dispatch({true,{"/api/v1/history-save-prepare-edit",sizeof("/api/v1/history-save-prepare-edit")-1},{reinterpret_cast<const char*>(image.data()),image.size()}},peer,[&](){return now;},[](){return true;},out.data(),out.size(),written)==H::Ok && written==8); };
		reserveSave(); CHECK(call("/api/v1/configuration",nullptr,0)==H::Busy && written==0);
		history.responseComplete(peer.connection,false,now); ++peer.connection;
		CHECK(call("/api/v1/configuration",nullptr,0)==H::Ok && written==base.size() && out==base);
		reserveSave(); history.responseComplete(peer.connection,true,now); ++peer.connection;
		CHECK(call("/api/v1/configuration",nullptr,0)==H::Busy && written==0);
		const auto reservedAt=now; now=reservedAt+29999; CHECK(call("/api/v1/configuration",nullptr,0)==H::Busy && written==0);
		now=reservedAt+30000; history.poll(now); CHECK(call("/api/v1/configuration",nullptr,0)==H::Ok && written==base.size() && out==base && !p.operations);
		f.scan(now-5); f.scan(now);
	}
	// 基準画像の応答消失後も旧候補の予約が消えるまで読戻しを許可しない。
	begin(); CHECK(call("/api/v1/configuration",nullptr,0)==H::Busy && written==0);
	api.responseComplete(peer.connection,true,now); ++peer.connection;
	CHECK(call("/api/v1/configuration",nullptr,0)==H::Busy && written==0);
	CHECK(!coordinator.physicalTarget(now).target);
	api.channelClosed(peer.channel); CHECK(call("/api/v1/configuration",nullptr,0)==H::Ok && written==base.size() && out==base);
	begin(); api.responseComplete(peer.connection,false,now); ++peer.connection;
	CHECK(call("/api/v1/configuration",nullptr,0)==H::Ok && written==base.size() && out==base);
	begin(); api.responseComplete(peer.connection,true,now); ++peer.connection;
	const auto start=now; now=start+29999; CHECK(call("/api/v1/configuration",nullptr,0)==H::Busy && written==0);
	now=start+30000; CHECK(call("/api/v1/configuration",nullptr,0)==H::Ok && written==base.size() && out==base);
	f.scan(now-5); f.scan(now);
	begin(); const auto first=peer.connection; CHECK(!coordinator.physical(1,now)); CHECK(upload()==H::Denied); api.responseComplete(first,true,now);
	peer.channel=2; CHECK(upload()==H::Denied); peer.channel=1; CHECK(upload()==H::Ok && coordinator.physicalTarget(now).target);
	api.responseComplete(peer.connection,true,now); CHECK(call("/api/v1/configuration-commit",token.data(),token.size())==H::Denied && runtime.matchesCaptured(base));
	begin(); api.responseComplete(peer.connection,true,now); CHECK(f.map.set(0,22,key(9))); CHECK(upload()==H::Conflict && !coordinator.physicalTarget(now).target); CHECK(runtime.apply(base,now,true,true));
	begin(); api.responseComplete(peer.connection,true,now); const auto ticket=coordinator.beginFido(); CHECK(ticket && coordinator.finishFido(ticket)); CHECK(upload()==H::Denied);
	begin(); api.responseComplete(peer.connection,false,now); CHECK(upload()==H::Denied);
	begin(); api.responseComplete(peer.connection,true,now); CHECK(call("/api/v1/configuration-cancel",token.data(),token.size())==H::Ok && upload()==H::Denied);
	begin(); api.responseComplete(peer.connection,true,now); now+=30000; CHECK(upload()==H::Denied); f.scan(now-5); f.scan(now);
	begin(); api.responseComplete(peer.connection,true,now); CHECK(upload()==H::Ok); api.responseComplete(peer.connection,true,now);
	CHECK(coordinator.physical(2,now)); CHECK(call("/api/v1/configuration-commit",token.data(),token.size())==H::Ok && runtime.matchesCaptured(candidate) && !p.operations);
}
void testCompactHistoryManager(){
	Port p; ApprovalFixture f(p); CHECK(f.boot(p)); auto yes=[](){return true;}; auto clock=[](){return 5u;}; using Result=StagedStoreResult;
	CHECK(f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved); f.scan(0); f.scan(5);
	HistoryEditRequest edit{}; edit.kind=HistoryEditKind::Rename; edit.id=1; edit.nameLength=1; edit.name[0]='A';
	HistoryResizeContext context{BoardId,1,1}; HistoryEditStatus status{}; std::uint64_t proposal=0;
	CHECK(f.store.prepareHistoryEdit(context,edit,status,proposal,yes) && status==HistoryEditStatus::Ready && proposal);
	const auto operations=p.operations; auto changed=edit; changed.name[0]='B';
	CHECK(f.store.confirmHistoryEdit(context,changed,proposal,true,yes)==Result::Conflict);
	CHECK(f.store.confirmHistoryEdit(context,edit,proposal,true,yes)==Result::Conflict && p.operations==operations);
	CHECK(f.store.prepareHistoryEdit(context,edit,status,proposal,yes) && proposal);
	CHECK(f.map.set(0,22,key(9))); CHECK(f.store.confirmHistoryEdit(context,edit,proposal,true,yes)==Result::Conflict && p.operations==operations);
	CHECK(f.map.set(0,22,defaultKeymap()[22]));
	ManagerAccess access({true,false,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); CHECK(access.select(ManagerMode::Basic,true));
	ManagerHistoryWrite<Approval> writer(f.store,access,coordinator,BoardId); ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true,1}; std::uint64_t target=0;
	CHECK(writer.prepareEdit(peer,1,edit,status,target,clock,yes) && target); CHECK(coordinator.physical(1,5)); CHECK(writer.confirm(peer,target,true,clock,yes)==Result::Pending);
	auto advance=[&](){ auto result=Result::Pending; for(unsigned i=0;i<110 && result==Result::Pending;++i){ result=writer.advance(clock,yes,[](){return HistoryApplyEvidence{5,true,true};}); } return result; };
	CHECK(advance()==Result::Saved && f.store.revision()==2);
	ConfigPacket request{},response{}; imageWrite32(request.data()+4,2); CHECK(f.store.entryDiagnostic(request,response)==0 && response[15]==1); CHECK(f.store.entryName(request,response)==0 && response[8]=='A');
	Approval::HistoryView view{}; CHECK(writer.prepareResize(peer,2,{2,2},nullptr,0,view,target,clock,yes) && target && view.status==HistorySnapshotResizeStatus::AwaitingConfirmation); CHECK(coordinator.physical(2,5)); CHECK(writer.confirm(peer,target,true,clock,yes)==Result::Pending && advance()==Result::Saved);
	CHECK(f.store.revision()==3); f.store.diagnostic(response); CHECK(response[5]==2 && response[6]==2 && response[8]==1);
}
void testDeviceAndHistoryRead(){
	Port p; ApprovalFixture f(p); constexpr std::uint64_t device=0x1122334455667788ull; CHECK(f.boot(p,device)); auto yes=[](){return true;};
	CHECK(f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved);
	Approval::SaveImage baseline{},actual{}; CHECK(f.store.captureManagerSave(baseline)); std::size_t n=0;
	CHECK(!f.store.readCommittedHistoryImage({BoardId,1,1},1,actual.data(),actual.size(),n,yes) && !n);
	CHECK(!f.store.readCommittedHistoryImage({device,1,2},1,actual.data(),actual.size(),n,yes) && !n);
	CHECK(!f.store.readCommittedHistoryImage({device,1,1},99,actual.data(),actual.size(),n,yes) && !n);
	CHECK(f.store.readCommittedHistoryImage({device,1,1},1,actual.data(),actual.size(),n,yes) && n==actual.size() && baseline==actual);
	unsigned calls=0; CHECK(!f.store.readCommittedHistoryImage({device,1,1},1,actual.data(),actual.size(),n,[&](){return ++calls<5;}) && !n && std::all_of(actual.begin(),actual.end(),[](std::uint8_t b){return b==0;}));
	HistoryEditRequest edit{}; edit.id=1; edit.nameLength=1; edit.name[0]='D'; HistoryEditStatus status{}; std::uint64_t proposal=0;
	CHECK(!f.store.prepareHistoryEdit({BoardId,1,1},edit,status,proposal,yes));
	CHECK(f.store.prepareHistoryEdit({device,1,1},edit,status,proposal,yes) && proposal);
	CHECK(!f.store.readCommittedHistoryImage({device,1,1},1,actual.data(),actual.size(),n,yes));
	CHECK(f.store.confirmHistoryEdit({device,1,1},edit,proposal,true,yes)==StagedStoreResult::Pending && f.finish()==R::Saved);
}
// 可変長履歴を既存Secure専用バックアップ読取り境界へ接続する。
void testCompactBackup(){
	Port p; ApprovalFixture f(p); constexpr std::uint64_t device=0x1122334455667788ull; CHECK(f.boot(p,device)); auto yes=[](){return true;};
	f.scan(0); f.scan(5); InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={30,2,0,1000};
	CHECK(f.master.applyInputExtensions(c,Reserved,5,true,true) && f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved);
	Approval::CommittedEntry out{},expected{}; Approval::SaveImage image{}; CHECK(f.store.captureManagerSave(image));
	const auto revision=f.store.revision(); const auto operations=p.operations; const auto before=p.data;
	CHECK(out.size()==3152 && f.store.readCommittedHistoryEntry({device,1,revision},1,out,yes)); expected=out;
	CHECK(out[3]==2 && imageRead32(out.data()+8)==3072 && std::equal(image.begin(),image.end(),out.begin()+80));
	Codec codec(f.map,Reserved); Codec::Entry entry{}; InputExtensionsConfig scratch{};
	CHECK(Approval::Backup::decode(codec,BoardId,out,scratch,entry) && entry.info.id==1 && entry.info.active && entry.extensionsSize==32 && scratch.triggerCount==1);
	for(auto i:{0u,3u,4u,8u,12u,20u,21u,22u,56u,80u,84u,96u,3151u}){ auto bad=out; bad[i]^=0xff; CHECK(!Approval::Backup::decode(codec,BoardId,bad,scratch,entry) && !entry.keymap); }
	{ auto bad=out; imageWrite32(bad.data()+16,0); CHECK(!Approval::Backup::decode(codec,BoardId,bad,scratch,entry) && !entry.keymap); }
	auto zero=[&](){return std::all_of(out.begin(),out.end(),[](std::uint8_t b){return !b;});};
	CHECK(!f.store.readCommittedHistoryEntry({device,1,revision+1},1,out,yes) && zero());
	CHECK(!f.store.readCommittedHistoryEntry({BoardId,1,revision},1,out,yes) && zero());
	CHECK(!f.store.readCommittedHistoryEntry({device,1,revision},99,out,yes) && zero());
	unsigned checks=0; CHECK(f.store.readCommittedHistoryEntry({device,1,revision},1,out,[&](){++checks;return true;}));
	for(unsigned limit=1;limit<=checks;++limit){ unsigned calls=0; out.fill(0xff); CHECK(!f.store.readCommittedHistoryEntry({device,1,revision},1,out,[&](){return ++calls<limit;}) && zero()); }
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerHistoryBackupSource<Approval> source(f.store,access,owner,coordinator,device);
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true}; std::uint32_t now=5; auto clock=[&](){return now;}; unsigned sinks=0;
	auto sink=[&](const Approval::CommittedEntry& b){++sinks; CHECK(b==expected && !coordinator.beginFido()); return true;};
	auto run=[&](){const bool ok=source.withEntry(peer,out,clock,sink); CHECK(zero()); return ok;};
	CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation(); CHECK(!source.begin(peer,revision,1,now) && !run());
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); peer.transport=ManagerTransport::VerifiedHttps; CHECK(!source.begin(peer,revision,1,now) && !run());
	const auto login=owner.beginLogin(1,peer.transport,now); CHECK(login && owner.complete(1,login,true,now));
	auto auth=[&](){const auto attempt=source.begin(peer,revision,1,now); CHECK(attempt && owner.complete(1,attempt,true,now));};
	auth(); CHECK(run() && sinks==1 && !run());
	auth(); CHECK(!source.withEntry(peer,out,clock,[&](const Approval::CommittedEntry&){owner.lock(); return true;}) && zero());
	CHECK(p.operations==operations && p.data==before && p.entries==p.leaves);
}
// 上書きの事前確認は完全性検証済み旧画像と確定履歴が一致する場合に限定する。
void testRestoreBackupGuard(){
	Port p; ApprovalFixture f(p); constexpr std::uint64_t device=0x1122334455667788ull; CHECK(f.boot(p,device)); auto yes=[](){return true;};
	f.scan(0); f.scan(5); CHECK(f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved);
	Approval::CommittedEntry scratch{},backup{}; const auto revision=f.store.revision(); const auto operations=p.operations; const auto before=p.data;
	CHECK(f.store.readCommittedHistoryEntry({device,1,revision},1,backup,yes));
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerHistoryRestoreBackupGuard<Approval> guard(f.store,access,owner,coordinator,device);
	ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true,1}; std::uint32_t now=5; auto clock=[&](){return now;}; bool trusted=true; auto trust=[&](){return trusted;};
	auto zero=[&](){return std::all_of(scratch.begin(),scratch.end(),[](std::uint8_t b){return !b;});};
	auto decode=[&](auto visit){return visit(backup);};
	auto verify=[&](){scratch.fill(0xff); const bool ok=guard.verify(peer,scratch,clock,trust,decode); CHECK(zero()); return ok;};
	auto begin=[&](){return guard.begin(peer,revision,1,now);};
	auto login=[&](){ const auto a=owner.beginLogin(1,peer.transport,now); CHECK(a && owner.complete(1,a,true,now)); };
	auto auth=[&](){const auto a=begin(); CHECK(a && owner.complete(1,a,true,now));};
	CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation(); CHECK(!begin() && !verify());
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); peer.transport=ManagerTransport::VerifiedHttps; CHECK(!begin() && !verify()); login();
	CHECK(!guard.begin(peer,revision,0,now) && !guard.begin(peer,revision+1,1,now));
	CHECK(begin() && !verify()); auth(); backup[80]^=1; CHECK(!verify()); backup[80]^=1;
	auth(); CHECK(!guard.verify(peer,scratch,clock,trust,[&](auto visit){visit(backup); return false;}) && zero());
	auth(); CHECK(!guard.verify(peer,scratch,clock,trust,[&](auto visit){visit(backup); return visit(backup);}) && zero());
	auth(); CHECK(!guard.verify(peer,scratch,clock,trust,[&](auto visit){return visit(scratch);}) && zero());
	auth(); CHECK(!guard.verify(peer,scratch,clock,trust,[&](auto visit){const bool result=visit(backup); trusted=false; return result;}) && zero()); trusted=true;
	const auto context=[&](){return ManagerHistoryRestoreContext{device,peer.channel,peer.generation,owner.sessionId(peer.channel,now),revision,1};};
	auth(); CHECK(verify()); const auto old=context(); CHECK(guard.allowed(old,now,trust));
	auto other=old; other.destination=2; CHECK(!guard.allowed(other,now,trust) && guard.allowed(old,now,trust));
	now+=29999; CHECK(guard.allowed(old,now,trust)); ++now; CHECK(!guard.allowed(old,now,trust) && !guard.allowed(old,now-1,trust));
	auth(); CHECK(verify()); trusted=false; CHECK(!guard.allowed(context(),now,trust)); trusted=true; CHECK(!guard.allowed(context(),now,trust));
	auth(); CHECK(verify()); const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido)); CHECK(!guard.allowed(context(),now,trust));
	auth(); CHECK(verify()); owner.lock(); CHECK(!guard.allowed(old,now,trust)); login(); CHECK(!guard.allowed(context(),now,trust));
	auth(); CHECK(verify()); guard.channelClosed(2); CHECK(guard.allowed(context(),now,trust)); guard.channelClosed(1); CHECK(!guard.allowed(context(),now,trust));
	CHECK(p.operations==operations && p.data==before && p.entries==p.leaves && !coordinator.writeActive());
}
// 追加・全履歴復元の事前確認を現用KCH全画像へ拘束する。
void testRestoreWholeBackupGuard(){
	using I=HistoryImportStatus; using W=StagedStoreResult;
	Port p; ApprovalFixture f(p); constexpr std::uint64_t device=0x88776655; CHECK(f.boot(p,device)); auto yes=[](){return true;};
	f.scan(0); f.scan(5); CHECK(f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved);
	Fixture snapshot(p); CHECK(snapshot.boot(p)==S::CompactV2); const auto original=snapshot.current; auto backup=original;
	Approval::CommittedEntry entry{},scratch{}; CHECK(f.store.readCommittedHistoryEntry({device,1,1},1,entry,yes));
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerHistoryRestoreBackupGuard<Approval> guard(f.store,access,owner,coordinator,device);
	ManagerHistoryBackupRestore<Approval> restore(f.store,access,coordinator,device);
	ManagerHttpPeer peer{1,0,ManagerTransport::Http,true,1}; std::uint32_t now=5; auto clock=[&](){return now;}; bool trusted=true; auto trust=[&](){return trusted;};
	const auto ops=p.operations; const auto flash=p.data; unsigned physical=0;
	auto begin=[&](bool whole){return guard.beginWhole(peer,f.store.revision(),whole,now);};
	auto auth=[&](bool whole){const auto a=begin(whole); CHECK(a && owner.complete(peer.channel,a,true,now));};
	auto verify=[&](){return guard.verifyWhole(peer,clock,trust,[&](auto visit){return visit(backup);});};
	auto context=[&](bool whole){return ManagerHistoryRestoreContext{device,peer.channel,peer.generation,owner.sessionId(peer.channel,now),f.store.revision(),0,whole};};
	CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation(); CHECK(!begin(false) && !verify());
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); peer.transport=ManagerTransport::VerifiedHttps; CHECK(!begin(false) && !verify());
	const auto login=owner.beginLogin(1,peer.transport,now); CHECK(login && owner.complete(1,login,true,now));
	CHECK(begin(false) && !verify()); auth(false); backup.back()^=1; CHECK(!verify()); backup=original;
	auth(false); CHECK(!guard.verifyWhole(peer,clock,trust,[&](auto visit){visit(backup); return visit(backup);}));
	auth(false); CHECK(!guard.verifyWhole(peer,clock,trust,[&](auto visit){visit(backup); return false;}));
	auth(false); CHECK(!guard.verifyWhole(peer,clock,trust,[&](auto visit){const auto ok=visit(backup); trusted=false; return ok;})); trusted=true;
	auth(false); CHECK(!guard.verify(peer,scratch,clock,trust,[&](auto visit){return visit(entry);})); CHECK(!verify());
	const auto single=guard.begin(peer,1,1,now); CHECK(single && owner.complete(1,single,true,now)); CHECK(!verify());
	auth(false); p.failRead=0xf4000; CHECK(!verify()); p.failRead=0;
	auth(false); CHECK(verify()); CHECK(guard.allowed(context(false),now,trust) && !guard.allowed(context(true),now,trust));
	CHECK(!guard.allowed(context(false),now+30000,trust) && !guard.allowed(context(false),now,trust));
	auth(false); CHECK(verify()); guard.channelClosed(1); CHECK(!guard.allowed(context(false),now,trust));
	auth(false); CHECK(verify()); CHECK(backup==original && p.operations==ops && p.data==flash && !coordinator.writeActive());
	ManagerHistoryBackupRestore<Approval>::Preview preview{}; std::uint64_t id=0;
	auto addPermit=[&](){return guard.allowed(context(false),now,trust);}; auto wholePermit=[&](){return guard.allowed(context(true),now,trust);};
	CHECK(restore.prepareWhole(peer,1,original,preview,id,clock,wholePermit)==I::Conflict && !id);
	CHECK(restore.prepareSingle(peer,1,entry,0,preview,id,clock,addPermit)==I::Ready);
	auto save=[&](auto permit){const auto a=restore.beginReauth(peer,id,now); CHECK(a && owner.complete(1,a,true,now)); CHECK(coordinator.physical(++physical,now)); CHECK(restore.confirm(peer,id,true,clock,permit)==W::Pending); auto result=W::Pending; for(unsigned i=0;i<110 && result==W::Pending;++i){ result=restore.advance(clock,permit); } CHECK(result==W::Saved && !restore.pending());};
	save(addPermit); CHECK(f.store.revision()==2 && !addPermit());
	CHECK(snapshot.service.read(snapshot.current,snapshot.scratch,snapshot.view,yes)==S::CompactV2); backup=snapshot.current;
	auth(true); CHECK(verify() && wholePermit() && !addPermit());
	CHECK(restore.prepareSingle(peer,2,entry,0,preview,id,clock,addPermit)==I::Conflict && !id);
	CHECK(restore.prepareWhole(peer,2,original,preview,id,clock,wholePermit)==I::Ready && preview.beforeCount==2 && preview.afterCount==1);
	save(wholePermit); CHECK(f.store.revision()==3 && !wholePermit() && !coordinator.writeActive() && p.entries==p.leaves);
	CHECK(f.store.readCommittedHistoryEntry({device,1,3},1,scratch,yes)); CHECK(scratch==entry);
}
// 可変長の復元候補で現用・保護項目・KCIXを維持し、失敗時は候補を変更しない。
void testCompactImport(){
	using Import=HistoryCompactImport<Codec>; using I=HistoryImportStatus;
	Port p; seedLegacy(p); Fixture f(p); auto yes=[](){return true;};
	CHECK(f.boot(p)==S::LegacyV1); const auto legacy=f.current;
	CHECK(f.service.beginMigration(f.current,f.scratch,1,true,yes)==R::Pending); f.finish();
	CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::CompactV2); const auto initial=f.current;
	f.scan(0); f.scan(5); InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={30,2,0,1000};
	CHECK(f.master.applyInputExtensions(c,Reserved,5,true,true)); Runtime::Entry next{}; CHECK(f.runtime.capture(f.saved,Reserved,next));
	CHECK(f.service.beginActiveSave(f.current,f.candidate,f.scratch,next,2,yes)==R::Pending); f.finish();
	CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::CompactV2 && f.view.count==2 && f.view.revision==3);
	// 旧版の実Codecが出力した単一バックアップを検証する。
	using Old=HistorySnapshot<Codec::LegacyImageBytes,10>; Old old; HistoryRuntime::Codec oldCodec(f.map);
	CHECK(old.decode(legacy,BoardId,Geometry,oldCodec)); Import::Backup::LegacyBytes oldEntry{};
	CHECK(HistoryBackupEntry<Old>::encode(old,1,BoardId,Geometry,oldEntry,oldCodec));
	Codec::Entry oldView{}; CHECK(Import::Backup::decode(f.codec,BoardId,oldEntry,f.scratch,oldView) && !oldView.extensionsSize && !oldView.extensions);
	for(auto offset:{3u,4u,12u,20u,22u,79u,2031u}){ auto bad=oldEntry; bad[offset]^=0x80; CHECK(!Import::Backup::decode(f.codec,BoardId,bad,f.scratch,oldView) && !oldView.keymap); }
	const auto base=f.current; Import::Backup::Bytes entry{}; CHECK(Import::Backup::encode(f.codec,BoardId,Geometry,f.view,1,f.scratch,entry));
	f.candidate.fill(0xa5); const auto sentinel=f.candidate;
	auto single=[&](std::uint32_t target,std::uint32_t revision){return Import::single(f.codec,base,entry,target,BoardId,revision,Geometry,f.scratch,f.candidate);};
	CHECK(single(0,2)==I::Conflict && f.candidate==sentinel); CHECK(single(1,3)==I::Protected && f.candidate==sentinel); CHECK(single(2,3)==I::Conflict && f.candidate==sentinel);
	{ auto bad=entry; bad[4]^=1; CHECK(Import::single(f.codec,base,bad,0,BoardId,3,Geometry,f.scratch,f.candidate)==I::Invalid && f.candidate==sentinel); }
	{ auto bad=entry; bad[20]|=8; CHECK(Import::single(f.codec,base,bad,0,BoardId,3,Geometry,f.scratch,f.candidate)==I::Protected && f.candidate==sentinel); }
	CHECK(single(0,3)==I::Ready && f.current==base); Codec::View out{}; CHECK(f.codec.decode(BoardId,Geometry,f.candidate,f.scratch,out) && out.revision==4 && out.count==3);
	CHECK(out.entries[0].info.active && out.entries[0].info.id==1 && out.entries[2].info.id==4 && !out.entries[2].info.active && out.entries[2].extensionsSize==32);
	{ Codec::Payload restored{}; CHECK(Import::single(f.codec,base,oldEntry,0,BoardId,3,Geometry,f.scratch,restored)==I::Ready); Codec::View view{};
		CHECK(f.codec.decode(BoardId,Geometry,restored,f.scratch,view) && view.count==3 && view.entries[0].extensionsSize==32 && view.entries[2].extensionsSize==0 && !view.entries[2].info.active); }
	const auto added=f.candidate; CHECK(Import::single(f.codec,added,entry,4,BoardId,4,Geometry,f.scratch,f.candidate)==I::Unchanged && f.candidate==added);
	CHECK(Import::single(f.codec,added,entry,0,BoardId,4,Geometry,f.scratch,f.candidate)==I::Ready); const auto full=f.candidate;
	CHECK(Import::single(f.codec,full,entry,0,BoardId,5,Geometry,f.scratch,f.candidate)==I::CapacityExceeded && f.candidate==full);
	CHECK(Import::whole(f.codec,base,base,BoardId,3,Geometry,f.scratch,f.candidate)==I::Unchanged && f.candidate==full);
	CHECK(Import::whole(f.codec,base,initial,BoardId,3,Geometry,f.scratch,f.candidate)==I::Protected && f.candidate==full);
	CHECK(Import::whole(f.codec,base,added,BoardId,3,Geometry,f.scratch,f.candidate)==I::Ready && f.candidate==added);
	CHECK(Import::whole(f.codec,initial,legacy,BoardId,2,Geometry,f.scratch,f.candidate)==I::Unchanged && f.candidate==added);
	CHECK(Import::whole(f.codec,base,added,BoardId,2,Geometry,f.scratch,f.candidate)==I::Conflict && f.candidate==added);
	// 復元候補を既存の二重バンクへ段階確定し、競合・中断時に旧画像を維持する。
	const auto ops=p.operations; auto no=[](){return false;};
	CHECK(f.service.beginPreparedImport(base,added,f.scratch,false,yes)==R::Denied && p.operations==ops);
	CHECK(f.service.beginPreparedImport(base,added,f.scratch,true,no)==R::Denied && p.operations==ops);
	CHECK(f.service.beginPreparedImport(initial,base,f.scratch,true,yes)==R::Invalid && p.operations==ops);
	CHECK(f.service.beginPreparedImport(added,full,f.scratch,true,yes)==R::Conflict && p.operations==ops);
	CHECK(f.service.beginPreparedImport(base,added,f.scratch,true,yes)==R::Pending && p.operations==ops);
	CHECK(f.service.advance(yes)==R::Pending && p.operations==ops+1);
	CHECK(f.service.advance(no)==R::Aborted);
	CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::CompactV2 && f.current==base);
	CHECK(f.service.beginPreparedImport(base,added,f.scratch,true,yes)==R::Pending); f.finish();
	CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::CompactV2 && f.current==added);
	Fixture reboot(p); CHECK(reboot.boot(p)==S::CompactV2 && reboot.current==added && reboot.runtime.matches(reboot.active(),reboot.compare,Reserved));
	// 保護された世代を同じIDの異なる内容で置換できない。
	Codec::View protectedView{}; CHECK(f.codec.decode(BoardId,Geometry,added,f.scratch,protectedView)); protectedView.entries[2].info.protectedEntry=true;
	Codec::Payload protectedImage{}; CHECK(f.codec.encode(BoardId,Geometry,protectedView,f.scratch,protectedImage));
	CHECK(Import::whole(f.codec,protectedImage,base,BoardId,4,Geometry,f.scratch,f.candidate)==I::Protected && f.candidate==added);
	CHECK(Import::single(f.codec,protectedImage,entry,4,BoardId,4,Geometry,f.scratch,f.candidate)==I::Protected && f.candidate==added);
}
// 復元の全段階で電源断相当の再起動を検証し、消去回数を集計する。
void testImportPowerLoss(){
	using Import=HistoryCompactImport<Codec>; using I=HistoryImportStatus;
	Port p; seedLegacy(p); Fixture f(p); auto yes=[](){return true;};
	CHECK(f.boot(p)==S::LegacyV1 && f.service.beginMigration(f.current,f.scratch,1,true,yes)==R::Pending); f.finish();
	CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::CompactV2);
	Import::Backup::Bytes entry{}; CHECK(Import::Backup::encode(f.codec,BoardId,Geometry,f.view,1,f.scratch,entry));
	const auto base=f.current; CHECK(Import::single(f.codec,base,entry,0,BoardId,2,Geometry,f.scratch,f.candidate)==I::Ready); const auto next=f.candidate;
	const auto ops=p.operations; const auto erases=p.erases; const auto original=p.data;
	CHECK(f.service.beginPreparedImport(base,next,f.scratch,true,yes)==R::Pending && p.operations==ops);
	for(unsigned i=0;i<=105;++i){
		if(i){ CHECK(f.service.advance(yes)==(i==105?R::Saved:R::Pending)); }
		Port cut=p; Fixture reboot(cut); CHECK(reboot.boot(cut)==S::CompactV2 && reboot.current==(i==105?next:base));
		CHECK(reboot.actions[22].usage==4 && cut.operations==p.operations);
	}
	CHECK(p.operations-ops==85 && std::equal(original.begin(),original.begin()+0xf4000,p.data.begin()) && std::equal(original.begin()+0xfe000,original.end(),p.data.begin()+0xfe000));
	unsigned sectors=0; for(std::size_t i=0;i<p.erases.size();++i){ CHECK(p.erases[i]-erases[i]<=1); sectors+=p.erases[i]-erases[i]; } CHECK(sectors==5);
	// 6回の確定書込みを交互のバンクへ行い、各物理セクターの消去が3回であることを確認する。
	const auto start=p.erases; const auto startOps=p.operations;
	for(unsigned i=0;i<6;++i){
		CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::CompactV2);
		HistoryEditRequest edit{}; edit.id=f.view.entries[1].info.id; edit.nameLength=1; edit.name[0]='A'+i;
		CHECK(f.service.beginEdit(f.current,f.candidate,f.scratch,edit,f.view.revision,true,yes)==R::Pending); f.finish();
	}
	CHECK(p.operations-startOps==6*85); for(std::size_t i=0;i<p.erases.size();++i){ CHECK(p.erases[i]-start[i]==3); }
	CHECK(p.entries==p.leaves && !p.active);
}
// 初回保存・旧8KiB移行・KCH v1/v2変換の全段階で再起動を検証する。
void testFormatPowerLoss(){
	auto yes=[](){return true;};
	for(unsigned mode=0;mode<4;++mode){
		Port p;
		if(mode==1){ seedOld8(p); }
		if(mode>=2){ seedLegacy(p); }
		Fixture f(p);
		if(mode==3){ CHECK(f.boot(p)==S::LegacyV1 && f.service.beginMigration(f.current,f.scratch,1,true,yes)==R::Pending); f.finish(); }
		const S before=mode==0?S::Empty:mode==1?S::Legacy8KiB:mode==2?S::LegacyV1:S::CompactV2;
		const S after=mode==3?S::LegacyV1:S::CompactV2;
		const std::uint32_t beforeRevision=mode==0?0:mode==3?2:1;
		const std::uint32_t afterRevision=mode<=1?1:beforeRevision+1;
		const auto probe=[&](Port& port,Fixture& fixture){ port.boot=true; const auto source=fixture.service.bootProbe(fixture.current,fixture.scratch,fixture.view,{3,3}); port.boot=false; return source; };
		CHECK(probe(p,f)==before && f.view.revision==beforeRevision);
		const auto base=f.current;
		const auto original=p.data;
		const auto ops=p.operations;
		Runtime::Entry initial{};
		if(mode==0){ CHECK(f.map.set(0,22,key(9)) && f.runtime.capture(f.saved,Reserved,initial)); }
		if(mode<=1){ CHECK(f.service.beginInitialize(f.current,f.scratch,{3,3},before,mode==0?&initial:nullptr,true,yes)==R::Pending); }
		else if(mode==2){ CHECK(f.service.beginMigration(f.current,f.scratch,beforeRevision,true,yes)==R::Pending); }
		else{ CHECK(f.service.beginDowngrade(f.current,f.scratch,beforeRevision,true,yes)==R::Pending); }
		CHECK(p.operations==ops && p.data==original);
		const auto next=f.current;
		for(unsigned i=0;i<=105;++i){
			if(i){ CHECK(f.service.advance(yes)==(i==105?R::Saved:R::Pending)); }
			Port cut=p; Fixture reboot(cut);
			const auto source=probe(cut,reboot);
			CHECK(source==(i==105?after:before));
			CHECK(reboot.view.revision==(i==105?afterRevision:beforeRevision));
			CHECK(reboot.current==(i==105?next:base));
			if(source!=S::Empty){ CHECK(reboot.runtime.restoreAtBoot(reboot.active(),Reserved,reboot.scratch) && reboot.actions[22].usage==(mode<=1?9:4)); }
			CHECK(cut.operations==p.operations && cut.data==p.data && !cut.active);
			CHECK(std::equal(original.begin(),original.begin()+0xf4000,cut.data.begin()) && std::equal(original.begin()+0xfe000,original.end(),cut.data.begin()+0xfe000));
		}
		CHECK(p.operations-ops==85 && p.entries==p.leaves && !p.active);
	}
}
// 物理操作の途中で電源断した画像を生成し、確定済みの別バンクを保護する。
void testTornHistoryWrite(){
	auto yes=[](){return true;};
	Port p;
	seedLegacy(p);
	Fixture f(p);
	CHECK(f.boot(p)==S::LegacyV1 && f.service.beginMigration(f.current,f.scratch,1,true,yes)==R::Pending);
	f.finish();
	CHECK(f.service.read(f.current,f.scratch,f.view,yes)==S::CompactV2 && f.view.revision==2);
	const auto base=f.current;
	HistoryEditRequest edit{};
	edit.id=1;
	edit.nameLength=1;
	edit.name[0]='T';
	CHECK(f.service.beginEdit(f.current,f.candidate,f.scratch,edit,2,true,yes)==R::Pending);
	const auto next=f.candidate;
	unsigned tested=0,physical=0;
	while(f.service.pending()){
		const auto before=p.data;
		const auto ops=p.operations;
		const auto result=f.service.advance(yes);
		if(p.operations==ops){ CHECK(result==R::Pending); continue; }
		CHECK(p.operations==ops+1 && (p.lastSize==256 || p.lastSize==4096));
		++physical;
		const bool commit=result==R::Saved;
		CHECK(commit || result==R::Pending);
		const auto off=p.lastOffset,n=p.lastSize;
		auto verify=[&](Port& cut,bool committed){
			Fixture reboot(cut);
			CHECK(reboot.boot(cut)==S::CompactV2 && reboot.current==(committed?next:base));
			CHECK(reboot.view.revision==(committed?3u:2u) && reboot.actions[22].usage==4 && cut.operations==p.operations && !cut.active);
			++tested;
		};
		// 先頭1バイト、半分、末尾1バイト未完了の消去・プログラムを模擬する。
		for(const auto prefix: {std::size_t{1},n/2,n-1}){
			Port cut=p;
			std::copy_n(before.begin()+off+prefix,n-prefix,cut.data.begin()+off+prefix);
			verify(cut,commit && prefix>=4);
		}
		// 各バイトの上位4ビットだけが新状態に変化した場合を模擬する。
		Port cut=p;
		for(std::size_t i=off;i<off+n;++i){ cut.data[i]=static_cast<std::uint8_t>((before[i]&0x0f)|(p.data[i]&0xf0)); }
		verify(cut,false);
		if(commit){
			// 4バイトのマーカーの全境界を個別に確認する。
			for(std::size_t prefix=0;prefix<=4;++prefix){
				Port marker=p;
				std::copy_n(before.begin()+off+prefix,n-prefix,marker.data.begin()+off+prefix);
				verify(marker,prefix==4);
			}
		}
	}
	CHECK(physical==85 && tested==345 && f.service.state()==R::Saved && p.entries==p.leaves);
}
// 旧確定バンクがない初回保存で、不完全マーカーを未確定扱いに戻さない。
void testTornFirstCommit(){
	auto yes=[](){return true;};
	for(bool old:{false,true}){
		Port p;
		if(old){ seedOld8(p); }
		Fixture f(p);
		const auto source=old?S::Legacy8KiB:S::Empty;
		p.boot=true;
		CHECK(f.service.bootProbe(f.current,f.scratch,f.view,{3,3})==source);
		p.boot=false;
		Runtime::Entry initial{};
		CHECK(f.runtime.capture(f.saved,Reserved,initial));
		CHECK(f.service.beginInitialize(f.current,f.scratch,{3,3},source,old?nullptr:&initial,true,yes)==R::Pending);
		for(unsigned i=0;i<104;++i){ CHECK(f.service.advance(yes)==R::Pending); }
		const auto before=p.data;
		CHECK(f.service.advance(yes)==R::Saved && p.lastSize==256);
		for(std::size_t prefix=0;prefix<=4;++prefix){
			Port cut=p;
			const auto off=p.lastOffset;
			std::copy_n(before.begin()+off+prefix,p.lastSize-prefix,cut.data.begin()+off+prefix);
			Fixture reboot(cut);
			cut.boot=true;
			const auto actual=reboot.service.bootProbe(reboot.current,reboot.scratch,reboot.view,{3,3});
			cut.boot=false;
			if(prefix==0){ CHECK(actual==source); }
			else if(prefix==4){ CHECK(actual==S::CompactV2 && reboot.view.revision==1); }
			else{ CHECK(actual==S::Invalid && !reboot.view.count); }
			CHECK(cut.operations==p.operations && std::equal(before.begin()+0xfe000,before.end(),cut.data.begin()+0xfe000));
		}
	}
}
// 復元専用再認証と物理承認を同じ共有Coordinatorで消費する。実認証器・復号は上位層の担当。
void testManagerRestore(){
	using I=HistoryImportStatus; using W=StagedStoreResult;
	Port p; ApprovalFixture f(p); constexpr std::uint64_t device=0x5544332211ull; CHECK(f.boot(p,device));
	auto yes=[](){return true;}; auto no=[](){return false;}; std::uint32_t now=5; auto clock=[&](){return now;};
	CHECK(f.map.set(0,22,key(4))); f.scan(0); f.scan(5); InputExtensionsConfig c; c.triggerCount=1; c.triggers[0]={30,2,0,1000}; c.tappingTerm=240;
	CHECK(f.master.applyInputExtensions(c,Reserved,5,true,true)); CHECK(f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved);
	Approval::CommittedEntry input{},actual{}; CHECK(f.store.readCommittedHistoryEntry({device,1,1},1,input,yes)); const auto original=input; const auto ops=p.operations;
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerHistoryBackupRestore<Approval> restore(f.store,access,coordinator,device);
	ManagerHttpPeer peer{1,0,ManagerTransport::Http,true}; ManagerHistoryBackupRestore<Approval>::Preview preview{}; std::uint64_t id=0,physical=0;
	auto prepare=[&](){return restore.prepareSingle(peer,f.store.revision(),input,0,preview,id,clock,yes);};
	auto auth=[&](){const auto attempt=restore.beginReauth(peer,id,now); CHECK(attempt && owner.complete(1,attempt,true,now));};
	auto approve=[&](){const auto target=coordinator.physicalTarget(now); CHECK(target.target==id && target.kind==ManagerWriteKind::ImportBackup && coordinator.physicalFor(target,++physical,now));};
	auto login=[&](){const auto attempt=owner.beginLogin(1,peer.transport,now); CHECK(attempt && owner.complete(1,attempt,true,now));};
	CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation(); CHECK(prepare()==I::Conflict && !id && !preview.revision);
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); peer.transport=ManagerTransport::VerifiedHttps; CHECK(prepare()==I::Conflict && !id);
	login(); CHECK(restore.prepareSingle(peer,1,input,0,preview,id,clock,no)==I::Conflict && !id);
	CHECK(prepare()==I::Ready && preview.revision==1 && preview.beforeCount==1 && preview.afterCount==2 && preview.afterBytes>preview.beforeBytes && preview.after[1].info.id==2);
	ManagerHttpPeer other=peer; other.channel=2; CHECK(!restore.beginReauth(other,id,now) && restore.confirm(other,id,true,clock,yes)==W::Denied);
	auth(); CHECK(restore.confirm(peer,id,true,clock,yes)==W::Denied && !restore.pending() && p.operations==ops);
	CHECK(prepare()==I::Ready); approve(); CHECK(restore.confirm(peer,id,true,clock,yes)==W::Denied && p.operations==ops);
	CHECK(prepare()==I::Ready); auth(); approve(); CHECK(restore.confirm(peer,id,false,clock,yes)==W::Denied && p.operations==ops);
	CHECK(prepare()==I::Ready); const auto fido=coordinator.beginFido(); CHECK(fido && coordinator.finishFido(fido)); restore.poll(now); CHECK(!restore.pending() && !restore.beginReauth(peer,id,now));
	CHECK(prepare()==I::Ready); auth(); approve(); CHECK(f.map.set(0,22,key(5))); CHECK(restore.confirm(peer,id,true,clock,yes)==W::Conflict && p.operations==ops); CHECK(f.map.set(0,22,key(4)));
	CHECK(prepare()==I::Ready); auth(); approve(); input.fill(0); CHECK(restore.confirm(peer,id,true,clock,yes)==W::Pending && p.operations==ops);
	CHECK(!coordinator.beginFido()); CHECK(restore.advance(clock,yes)==W::Pending && p.operations==ops+1); CHECK(restore.advance(clock,no)==W::Aborted && !restore.pending() && f.store.revision()==1);
	input=original; CHECK(prepare()==I::Ready); auth(); approve(); input.fill(0); CHECK(restore.confirm(peer,id,true,clock,yes)==W::Pending);
	auto result=W::Pending; for(unsigned i=0;i<110 && result==W::Pending;++i){ result=restore.advance(clock,yes); }
	CHECK(result==W::Saved && !restore.pending() && f.store.revision()==2 && f.actions[22].usage==4);
	CHECK(restore.confirm(peer,id,true,clock,yes)==W::Denied && f.store.readCommittedHistoryEntry({device,1,2},2,actual,yes));
	CHECK(actual[20]==1 && std::equal(original.begin()+80,original.end(),actual.begin()+80));
	// 全履歴は現用を完全一致で維持し、旧IDに依存せず未保護項目だけを置き換える。
	Codec codec(f.map,Reserved); Codec::Entry active{}; InputExtensionsConfig scratch{}; CHECK(Approval::Backup::decode(codec,BoardId,original,scratch,active));
	Codec::View incoming{}; incoming.board=BoardId; incoming.revision=7; incoming.count=2; incoming.entries[0]=active; incoming.entries[1]=active;
	incoming.entries[1].info={2,HistoryEntryKind::History,false,false,false}; incoming.entries[1].nameLength=1; incoming.entries[1].name[0]='H';
	Approval::HistoryPayload whole{}; CHECK(codec.encode(BoardId,Geometry,incoming,scratch,whole));
	CHECK(restore.prepareWhole(peer,2,whole,preview,id,clock,yes)==I::Ready && preview.beforeCount==2 && preview.afterCount==2 && preview.after[1].info.id==3);
	auth(); approve(); CHECK(restore.confirm(peer,id,true,clock,yes)==W::Pending); CHECK(restore.advance(clock,yes)==W::Pending); owner.lock(); CHECK(restore.advance(clock,yes)==W::Aborted && f.store.revision()==2);
	login(); CHECK(restore.prepareWhole(peer,2,whole,preview,id,clock,yes)==I::Ready); auth(); approve(); whole.fill(0); CHECK(restore.confirm(peer,id,true,clock,yes)==W::Pending);
	result=W::Pending; for(unsigned i=0;i<110 && result==W::Pending;++i){ result=restore.advance(clock,yes); }
	CHECK(result==W::Saved && f.store.revision()==3 && f.store.readCommittedHistoryEntry({device,1,3},3,actual,yes) && actual[20]==0 && actual[24]=='H');
	CHECK(!f.store.readCommittedHistoryEntry({device,1,3},2,actual,yes)); CHECK(p.entries==p.leaves && !coordinator.writeActive());
	// KCE v1も同じ予約と承認で追加し、現用のKCIX v3を保持する。
	using Old=HistorySnapshot<Codec::LegacyImageBytes,10>; Old old; HistoryRuntime::Codec oldCodec(f.map); HistoryRuntime::Codec::Legacy keys{}; Old::Image oldImage{};
	std::copy_n(original.data()+104,keys.size(),keys.begin()); CHECK(oldCodec.fromLegacy(BoardId,keys,oldImage)); CHECK(old.importLegacy(oldImage,BoardId,{3,3},Geometry,oldCodec));
	Approval::Backup::LegacyBytes oldEntry{}; CHECK(HistoryBackupEntry<Old>::encode(old,1,BoardId,Geometry,oldEntry,oldCodec));
	CHECK(restore.prepareSingle(peer,3,oldEntry,0,preview,id,clock,yes)==I::Ready && preview.afterCount==3 && preview.after[2].info.id==4);
	auth(); approve(); oldEntry.fill(0); CHECK(restore.confirm(peer,id,true,clock,yes)==W::Pending);
	result=W::Pending; for(unsigned i=0;i<110 && result==W::Pending;++i){ result=restore.advance(clock,yes); }
	CHECK(result==W::Saved && f.store.revision()==4 && f.store.readCommittedHistoryEntry({device,1,4},4,actual,yes));
	Codec::Entry restored{}; CHECK(Approval::Backup::decode(codec,BoardId,actual,scratch,restored) && !restored.extensionsSize && !restored.info.active);
	f.master.captureInputExtensions(c); CHECK(c.tappingTerm==240 && c.triggerCount==1 && p.entries==p.leaves && !coordinator.writeActive());
}
// 実KCEを返す試験用復号ポート。認証暗号の実装・検証ではない。
struct RestoreCryptoPort {
	Approval::CommittedEntry entry{};
	std::uint32_t now=5;
	unsigned calls=0,mode=0;
	bool allowed=true,trusted=true,productReady=true;
	ManagerHistoryRestoreContext expected{},received{};
	ManagerHistoryRestoreBackupGuard<Approval>* backupGuard=nullptr;
#if defined(KEYCORE_SS44_HISTORY_TEST_MBEDTLS)
	ManagerHistoryTransfer* transfer=nullptr;
	Approval::HistoryPayload* wholeScratch=nullptr;
	template<class Visit> bool decryptWhole(const ManagerHistoryRestoreContext& context,const std::uint8_t* data,std::size_t n,Visit visit){
		if(!wholeScratch || !transfer || !context.whole){ return false; }
		VaultMbedTlsAead aead;
		return transfer->open(context,HistoryTransferPurpose::Incoming,data,n,*wholeScratch,[&](){return now;},
			[&](const auto& c){return transferAllowed(c) && restoreAllowed(c);},aead,visit);
	}
	const std::uint32_t* transferTrust=nullptr;
	std::uint32_t transferTrustGeneration=0;
	bool transferAllowed(const ManagerHistoryRestoreContext& c) const{
		return trusted && transferTrust && *transferTrust==transferTrustGeneration && c==expected;
	}
#else
	template<class Visit> bool decryptWhole(const ManagerHistoryRestoreContext&,const std::uint8_t*,std::size_t,Visit){ return false; }
#endif
	std::uint32_t clock(){ return now; }
	bool secureReady(){ return trusted; }
	bool historyRestoreProductReady(){ return productReady; }
	bool restoreAllowed(const ManagerHistoryRestoreContext& context){ return allowed && trusted && context.valid() && context==expected && (!backupGuard || backupGuard->allowed(context,now,[&](){return trusted;})); }
	template<class Visit> bool decryptSingle(const ManagerHistoryRestoreContext& context,const std::uint8_t* data,std::size_t n,Visit visit){
		received=context; ++calls; if(!(context==expected)){ return false; } 
#if defined(KEYCORE_SS44_HISTORY_TEST_MBEDTLS)
		if(transfer){
			Approval::CommittedEntry plaintext{};
			VaultMbedTlsAead aead;
			return transfer->open(context,HistoryTransferPurpose::Incoming,data,n,plaintext,[&](){return now;},
				[&](const auto& c){return transferAllowed(c) && restoreAllowed(c);},aead,visit);
		}
#endif
		if(n!=3 || data[0]!=0xc3 || data[1]!=1 || data[2]!=42 || mode==1){ return false; }
		const bool ok=visit(entry); if(mode==2){ visit(entry); } if(mode==3){ return false; } if(mode==4){ allowed=false; } if(mode==5){ ++expected.destination; }
		return ok;
	}
};
struct RestoreEvalUi:ManagerHttpOwnerUi { static constexpr bool HistoryRestoreEnabled=true; };
void testWholeRestoreBoundaries(){
	using H=ManagerHttpStatus;
	Port port; ApprovalFixture f(port); CHECK(f.boot(port));
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHistoryBackupRestore<Approval> restore(f.store,access,coordinator,BoardId); RestoreCryptoPort crypto;
	ManagerHttpWholeHistoryRestore<Approval,RestoreCryptoPort> route(restore,access,owner,crypto);
	CHECK(access.select(ManagerMode::Secure,true));
	ManagerHttpPeer peer{21,access.generation(),ManagerTransport::VerifiedHttps,true,40};
	const auto login=owner.beginLogin(peer.channel,peer.transport,crypto.now);
	CHECK(login && owner.complete(peer.channel,login,true,crypto.now));
	crypto.expected={BoardId,peer.channel,peer.generation,owner.sessionId(peer.channel,crypto.now),1,0,true};
	std::array<std::uint8_t,8200> body{}; std::array<std::uint8_t,832> out{}; std::size_t used=0;
	const char path[]="/api/v1/history-restore-whole";
	auto part=[&](std::uint32_t offset,std::size_t length=8200){
		++peer.connection; imageWrite32(body.data(),1); imageWrite32(body.data()+4,offset); body[8]=0x80;
		const ManagerHttpRequest req{true,{path,sizeof(path)-1},{reinterpret_cast<const char*>(body.data()),length}};
		CHECK((!ManagerHttpHistoryRestore<Approval,RestoreCryptoPort>::matches(req)));
		return route.dispatch(req,peer,crypto.now,out.data(),out.size(),used);
	};
	auto done=[&](bool delivered=true){ CHECK(route.permit(peer,crypto.now)); route.responseComplete(peer.connection,delivered,crypto.now); };
	CHECK(part(8192)==H::Invalid && part(0,8199)==H::Invalid);
	CHECK(part(0)==H::Ok && used==1 && out[0]==1); done(false); CHECK(part(8192)==H::Invalid);
	CHECK(part(0)==H::Ok); done(); CHECK(part(0)==H::Invalid);
	CHECK(part(0)==H::Ok); done(); crypto.trusted=false; route.poll(crypto.now); crypto.trusted=true; CHECK(part(8192)==H::Invalid);
	CHECK(part(0)==H::Ok); done(); crypto.now+=30000; CHECK(part(8192)==H::Invalid);
	CHECK(part(0)==H::Ok); done(); CHECK(part(8192)==H::Ok && used==1 && out[0]==2); done();
	CHECK(part(16384,3896)==H::Denied && !restore.pending() && !port.operations && !coordinator.writeActive());
	CHECK(part(0)==H::Ok); done(); route.channelClosed(peer.channel); CHECK(part(8192)==H::Denied);
	const auto renewed=owner.beginLogin(peer.channel,peer.transport,crypto.now);
	CHECK(renewed && owner.complete(peer.channel,renewed,true,crypto.now));
	crypto.expected.session=owner.sessionId(peer.channel,crypto.now);
	CHECK(part(8192)==H::Invalid && !port.operations);
}
void testRestoreHttp(){
	using H=ManagerHttpStatus;
	Port p; ApprovalFixture f(p); constexpr std::uint64_t device=0x99887766; CHECK(f.boot(p,device)); auto yes=[](){return true;};
	CHECK(f.map.set(0,22,key(4))); f.scan(0); f.scan(5); CHECK(f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved);
	RestoreCryptoPort crypto; CHECK(f.store.readCommittedHistoryEntry({device,1,1},1,crypto.entry,yes));
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); ManagerHistoryBackupRestore<Approval> restore(f.store,access,coordinator,device);
	ManagerHttpHistoryRestore<Approval,RestoreCryptoPort> route(restore,access,owner,crypto); const ManagerHttpRoute routes[]={route.route()}; ManagerHttpRouter<1> router(access,routes);
	ManagerHttpPeer peer{1,0,ManagerTransport::Http,true,0}; std::array<std::uint8_t,832> out{}; std::array<std::uint8_t,11> body{}; std::array<std::uint8_t,8> id{}; std::size_t n=0; unsigned physical=0;
	auto call=[&](const char* path,const std::uint8_t* b,std::size_t size){ ++peer.connection; return router.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(b),size}},peer,crypto.now,out.data(),out.size(),n); };
	auto done=[&](bool ok=true){ return router.responseComplete(peer.connection,ok,crypto.now); };
	auto prepare=[&](){ imageWrite32(body.data(),f.store.revision()); body[8]=0xc3; body[9]=1; body[10]=42; return call("/api/v1/history-restore-prepare",body.data(),body.size()); };
	auto op=[&](const char* path){ return call(path,id.data(),id.size()); };
	auto readId=[&](){ std::copy_n(out.begin()+8,8,id.begin()); };
	auto login=[&](){ const auto a=owner.beginLogin(1,peer.transport,crypto.now); CHECK(a && owner.complete(1,a,true,crypto.now)); };
	auto authorize=[&](){ CHECK(op("/api/v1/history-restore-auth-begin")==H::Ok && n==4); const auto a=imageRead32(out.data()); CHECK(done() && owner.complete(1,a,true,crypto.now)); CHECK(coordinator.physical(++physical,crypto.now)); };
	auto reserve=[&](){ CHECK(prepare()==H::Ok && n==152 && !std::memcmp(out.data(),"KCRP",4) && out[4]==1 && out[5]==1 && out[6]==2 && imageRead32(out.data()+16)==1); readId(); CHECK(done()); };
	const auto ops=p.operations;
	CHECK(access.select(ManagerMode::Basic,true)); peer.generation=access.generation(); CHECK(prepare()==H::Denied && done() && !crypto.calls);
	CHECK(access.select(ManagerMode::Secure,true)); peer.generation=access.generation(); peer.transport=ManagerTransport::VerifiedHttps; CHECK(prepare()==H::Denied && done() && !crypto.calls); login();
	crypto.expected={device,peer.channel,peer.generation,owner.sessionId(peer.channel,crypto.now),f.store.revision(),0};
	const auto expected=crypto.expected;
	crypto.allowed=false; CHECK(prepare()==H::Denied && done() && !crypto.calls); crypto.allowed=true;
	// 事前バックアップの確認対象を別個体・チャネル・世代・認証・改訂・復元先へ流用しない。
	for(unsigned field=0;field<6;++field){
		crypto.expected=expected;
		switch(field){case 0: { ++crypto.expected.device; break; } case 1: { ++crypto.expected.channel; break; } case 2: { ++crypto.expected.generation; break; } case 3: { ++crypto.expected.session; break; } case 4: { ++crypto.expected.revision; break; } case 5: { ++crypto.expected.destination; break; }}
		CHECK(prepare()==H::Denied && done() && !crypto.calls && !restore.pending() && p.operations==ops);
	}
	crypto.expected=expected;
	imageWrite32(body.data()+4,1); CHECK(prepare()==H::Denied && done() && !crypto.calls); imageWrite32(body.data()+4,0);
	body[8]='K'; body[9]='C'; body[10]='E'; CHECK(call("/api/v1/history-restore-prepare",body.data(),body.size())==H::Denied && done() && !crypto.calls);
	for(unsigned mode=1;mode<=5;++mode){ crypto.mode=mode; CHECK(prepare()==H::Denied && done() && !restore.pending() && !n && p.operations==ops); crypto.allowed=true; crypto.expected=expected; CHECK(crypto.received==expected); } crypto.mode=0;
	CHECK(prepare()==H::Ok); readId(); CHECK(!done(false) && !restore.pending());
	reserve(); CHECK(op("/api/v1/history-restore-auth-begin")==H::Ok); CHECK(!done(false) && !restore.pending());
	reserve(); crypto.expected.destination=1; CHECK(op("/api/v1/history-restore-commit")==H::Conflict && done() && !restore.pending() && p.operations==ops); crypto.expected=expected;
	reserve(); authorize(); CHECK(op("/api/v1/history-restore-commit")==H::Ok && n==1 && out[0]==1 && restore.writing()); route.advance(yes); CHECK(p.operations==ops);
	CHECK(!router.responseComplete(peer.connection-1,true,crypto.now)); route.advance(yes); CHECK(p.operations==ops); CHECK(!done(false) && !restore.pending()); route.advance(yes); CHECK(p.operations==ops);
	reserve(); authorize(); CHECK(op("/api/v1/history-restore-commit")==H::Ok && out[0]==1 && done()); route.advance(yes); CHECK(p.operations==ops+1); crypto.allowed=false; route.advance(yes); CHECK(!restore.pending() && f.store.revision()==1); crypto.allowed=true;
	reserve(); authorize(); CHECK(op("/api/v1/history-restore-commit")==H::Ok && out[0]==1 && done()); CHECK(op("/api/v1/history-restore-commit")==H::Conflict && done());
	for(unsigned i=0;i<110 && restore.pending();++i){ route.advance(yes); }
	CHECK(!restore.pending() && f.store.revision()==2 && f.actions[22].usage==4 && !coordinator.writeActive());
	CHECK(op("/api/v1/history-restore-status")==H::Ok && n==1 && out[0]==2); CHECK(!done(false)); CHECK(op("/api/v1/history-restore-status")==H::Ok && out[0]==2 && done());
	CHECK(op("/api/v1/history-restore-commit")==H::Conflict && done()); CHECK(p.entries==p.leaves);
	// 実復元サービスをSecureページの選択式Routerに接続し、個体信頼喪失による予約取消を検証する。
	const ManagerHttpRoute inert{&crypto,[](const ManagerHttpRequest&){return true;},[](void*,const ManagerHttpRequest&,const ManagerHttpPeer&,std::uint32_t,std::uint8_t*,std::size_t,std::size_t& n){ n=0; return H::Denied; },[](void*,const ManagerHttpPeer&,std::uint32_t){return false;},[](void*,std::uint64_t,bool,std::uint32_t){},[](void*,std::uint64_t){}};
	ManagerHttpProductOwnerPage<RestoreCryptoPort,RestoreEvalUi> page(access,crypto,inert,inert,inert,inert,{},{},{},route.route());
	const char* path="/api/v1/history-restore-prepare"; imageWrite32(body.data(),f.store.revision()); crypto.expected.revision=f.store.revision();
	auto pagePrepare=[&](){ ++peer.connection; return page.api({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(body.data()),body.size()}},peer,crypto.now,out.data(),out.size(),n); };
	const auto savedOps=p.operations,cryptoCalls=crypto.calls;
	crypto.trusted=false; CHECK(pagePrepare()==H::Denied && crypto.calls==cryptoCalls && !restore.pending()); crypto.trusted=true;
	crypto.productReady=false; CHECK(pagePrepare()==H::Denied && crypto.calls==cryptoCalls && !restore.pending()); crypto.productReady=true;
	CHECK(pagePrepare()==H::Ok && restore.pending() && page.permit(peer) && crypto.calls==cryptoCalls+1);
	crypto.trusted=false; CHECK(!page.permit(peer)); crypto.trusted=true; CHECK(!page.permit(peer)); page.responseComplete(peer.connection,true);
	CHECK(!restore.pending() && p.operations==savedOps && f.store.revision()==2);
	// 保護基盤が配送中に失効した場合は、製品ページ経由の予約を破棄する。
	CHECK(pagePrepare()==H::Ok && restore.pending() && page.permit(peer));
	crypto.productReady=false; CHECK(!page.permit(peer)); crypto.productReady=true; CHECK(!page.permit(peer));
	page.responseComplete(peer.connection,true);
	CHECK(!restore.pending() && p.operations==savedOps && f.store.revision()==2 && !coordinator.writeActive());
	CHECK(pagePrepare()==H::Ok && restore.pending() && page.permit(peer)); page.channelClosed(peer.channel); CHECK(!restore.pending() && p.operations==savedOps && !coordinator.writeActive());
	// 実HTTPSページサービスで予約・確定応答を配送した後も、同じ信頼世代だけがFlashを進める。
	struct Trust { std::uint32_t generation=1; std::uint32_t trustGeneration() const{ return generation; } } trust;
	using Page=decltype(page);
	ManagerLwipPageService<Page,Page,Trust> service(access,page,page,trust);
	const char csrf[]="0123456789abcdef0123456789abcdef";
	std::array<char,5120> header{}; ManagerHttpView tail{};
	auto bind=[&](){ ++peer.connection; CHECK(service.render({false,{"/",1},{}},peer,csrf,header.data(),header.size(),n,&tail) && service.permit(peer)); service.responseComplete(peer.connection,true); };
	auto request=[&](const char* endpoint,const auto& payload){
		++peer.connection; return service.api({true,{endpoint,std::strlen(endpoint)},{reinterpret_cast<const char*>(payload.data()),payload.size()}},peer,crypto.now,out.data(),out.size(),n);
	};
	auto delivered=[&](){ CHECK(service.permit(peer)); service.responseComplete(peer.connection,true); };
	auto beginWrite=[&](){
		CHECK(request(path,body)==H::Ok); readId(); delivered();
		CHECK(request("/api/v1/history-restore-auth-begin",id)==H::Ok); const auto attempt=imageRead32(out.data()); delivered();
		CHECK(owner.complete(peer.channel,attempt,true,crypto.now) && coordinator.physical(++physical,crypto.now));
		CHECK(request("/api/v1/history-restore-commit",id)==H::Ok && out[0]==1);
	};
	login(); crypto.expected.session=owner.sessionId(peer.channel,crypto.now); bind(); beginWrite();
	service.advanceHistoryRestore(route,yes); CHECK(p.operations==savedOps); // 確定応答が未配送。
	delivered(); service.advanceHistoryRestore(route,[&](){ ++trust.generation; return true; });
	CHECK(!restore.pending() && !coordinator.writeActive() && p.operations==savedOps && f.store.revision()==2);
	service.channelClosed(peer.channel);
	login(); crypto.expected.session=owner.sessionId(peer.channel,crypto.now); bind(); beginWrite(); delivered();
	crypto.productReady=false; service.advanceHistoryRestore(route,yes); crypto.productReady=true;
	CHECK(!restore.pending() && !coordinator.writeActive() && p.operations==savedOps && f.store.revision()==2);
	service.channelClosed(peer.channel);
	login(); crypto.expected.session=owner.sessionId(peer.channel,crypto.now); bind(); beginWrite(); delivered();
	service.advanceHistoryRestore(route,yes); CHECK(restore.pending() && p.operations==savedOps+1);
	service.channelClosed(peer.channel);
	service.advanceHistoryRestore(route,yes); CHECK(!restore.pending() && f.store.revision()==2 && p.operations==savedOps+1);

	// 実Flashとの旧画像照合を上書きの復元許可へ接続する。暗号文の復号だけを模擬する。
	owner.lock(); login(); ManagerHistoryRestoreBackupGuard<Approval> backupGuard(f.store,access,owner,coordinator,device); crypto.backupGuard=&backupGuard;
	crypto.expected={device,peer.channel,peer.generation,owner.sessionId(peer.channel,crypto.now),2,2}; imageWrite32(body.data()+4,2);
	Approval::CommittedEntry oldBackup{},scratch{}; CHECK(f.store.readCommittedHistoryEntry({device,peer.channel,2},2,oldBackup,yes));
	crypto.entry[21]=1; std::fill_n(crypto.entry.begin()+24,32,0); crypto.entry[24]='Z';
	CHECK(prepare()==H::Denied && done() && !restore.pending());
#if defined(KEYCORE_SS44_HISTORY_TEST_MBEDTLS)
	// アンカー・通信相手は模擬。鍵配信APIを製品へ登録せず、試験内で配送結果だけを模擬する。
	struct Entropy {
		mbedtls_entropy_context entropy;
		mbedtls_ctr_drbg_context rng;
		Entropy(){ mbedtls_entropy_init(&entropy); mbedtls_ctr_drbg_init(&rng); CHECK(mbedtls_ctr_drbg_seed(&rng,mbedtls_entropy_func,&entropy,nullptr,0)==0); }
		~Entropy(){ mbedtls_ctr_drbg_free(&rng); mbedtls_entropy_free(&entropy); }
	} random;
	const auto rng=[&](std::uint8_t* out,std::size_t size){return mbedtls_ctr_drbg_random(&random.rng,out,size)==0;};
	VaultMbedTlsAead aead; ManagerHistoryTransfer transfer(access,owner,coordinator,device);
	crypto.transfer=&transfer; crypto.transferTrust=&trust.generation; crypto.transferTrustGeneration=trust.generation;
	const auto clock=[&](){return crypto.now;};
	const auto permit=[&](const auto& ctx){return crypto.transferAllowed(ctx);};
	using Purpose=HistoryTransferPurpose;
	constexpr auto CipherBytes=ManagerHistoryTransfer::HeaderBytes+std::tuple_size<Approval::CommittedEntry>::value+ManagerHistoryTransfer::TagBytes;
	using Cipher=std::array<std::uint8_t,CipherBytes>;
	const auto issue=[&](const Approval::CommittedEntry& plaintext,Purpose purpose,Cipher& cipher,bool delivered){
		const auto grant=transfer.issue(peer,crypto.expected,purpose,plaintext.size(),clock,permit,rng,
			[&](const ManagerHistoryTransfer::Header& h,const SecretBuffer<32>& key){
				std::copy(h.begin(),h.end(),cipher.begin());
				return aead.seal(key.data(),h.data()+52,h.data(),h.size(),plaintext.data(),plaintext.size(),cipher.data()+h.size(),cipher.data()+h.size()+plaintext.size());
			});
		CHECK(grant && transfer.delivered(grant,peer,delivered,clock,permit)==delivered);
	};
	bind();
	const auto prove=[&](const Approval::CommittedEntry& backup){
		const auto a=backupGuard.begin(peer,2,2,crypto.now); CHECK(a && owner.complete(peer.channel,a,true,crypto.now));
		Cipher cipher{}; issue(backup,Purpose::PreviousEntry,cipher,true); Approval::CommittedEntry plain{};
		return backupGuard.verify(peer,scratch,clock,yes,[&](auto visit){return transfer.open(crypto.expected,Purpose::PreviousEntry,cipher.data(),cipher.size(),plain,clock,permit,aead,visit);});
	};
	CHECK(!prove(crypto.entry) && prove(oldBackup));
	Cipher cipher{}; std::array<std::uint8_t,8+CipherBytes> encryptedBody{};
	imageWrite32(encryptedBody.data(),2); imageWrite32(encryptedBody.data()+4,2);
	const auto submit=[&](){std::copy(cipher.begin(),cipher.end(),encryptedBody.begin()+8); return request(path,encryptedBody);};
	const auto denied=[&](){ CHECK(submit()==H::Denied && !restore.pending() && f.store.revision()==2 && p.operations==savedOps+1); delivered(); };
	issue(crypto.entry,Purpose::Incoming,cipher,false); denied(); // 未配送の鍵は使えない。
	issue(crypto.entry,Purpose::Incoming,cipher,true); cipher.back()^=1; denied();
	cipher.back()^=1; denied(); // 正しいタグへ戻しても消費済み。
	issue(crypto.entry,Purpose::Incoming,cipher,true); ++trust.generation;
	CHECK(submit()==H::Denied && !transfer.poll(clock(),permit) && !restore.pending() && f.store.revision()==2);
	service.channelClosed(peer.channel); login();
	crypto.expected.session=owner.sessionId(peer.channel,crypto.now); crypto.transferTrustGeneration=trust.generation;
	bind(); CHECK(prove(oldBackup)); denied(); // 新しい信頼世代・認証でも旧暗号文は拒否する。
	issue(crypto.entry,Purpose::Incoming,cipher,true);
	CHECK(submit()==H::Ok && n==192 && imageRead32(out.data()+16)==2); readId(); delivered();
#else
	auto prove=[&](const Approval::CommittedEntry& backup){ const auto a=backupGuard.begin(peer,2,2,crypto.now); CHECK(a && owner.complete(peer.channel,a,true,crypto.now)); return backupGuard.verify(peer,scratch,[&](){return crypto.now;},yes,[&](auto visit){return visit(backup);}); };
	CHECK(!prove(crypto.entry) && prepare()==H::Denied && done()); CHECK(prove(oldBackup));
	bind(); CHECK(request(path,body)==H::Ok && n==192 && imageRead32(out.data()+16)==2); readId(); delivered();
#endif
	CHECK(request("/api/v1/history-restore-auth-begin",id)==H::Ok); const auto attempt=imageRead32(out.data()); delivered();
	CHECK(owner.complete(peer.channel,attempt,true,crypto.now) && coordinator.physical(++physical,crypto.now));
	CHECK(request("/api/v1/history-restore-commit",id)==H::Ok && out[0]==1); delivered();
	for(unsigned i=0;i<110 && restore.pending();++i){ service.advanceHistoryRestore(route,yes); }
	CHECK(!restore.pending() && f.store.revision()==3 && f.actions[22].usage==4);
	CHECK(!backupGuard.allowed(crypto.expected,crypto.now,yes)); CHECK(request("/api/v1/history-restore-status",id)==H::Ok && out[0]==2); delivered();
	CHECK(f.store.readCommittedHistoryEntry({device,peer.channel,3},2,scratch,yes) && scratch[24]=='Z' && scratch[21]==1);
	service.channelClosed(peer.channel);
	CHECK(!coordinator.writeActive() && p.entries==p.leaves);
}
void testManagerFormat(){
	using H=ManagerHttpStatus; auto yes=[](){return true;}; auto clock=[](){return 5u;};
	for(bool old:{false,true}){
		Port p; if(old){ seedOld8(p); }else{ seedLegacy(p); } ApprovalFixture f(p); constexpr std::uint64_t device=0x8877665544332211ull; CHECK(f.boot(p,device));
		ConfigPacket diagnostic{}; f.store.diagnostic(diagnostic); CHECK(diagnostic[4]==(old?6:4));
		ManagerAccess access({true,false,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner); CHECK(access.select(ManagerMode::Basic,true));
		ManagerHistoryWrite<Approval> writer(f.store,access,coordinator,device); ManagerHttpHistory<Approval> api(writer,access,owner); ManagerHttpHistoryRead<Approval> reader(f.store,access,owner,coordinator,device);
		ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true,1}; std::array<std::uint8_t,48> body{}; Approval::SaveImage out{}; std::size_t n=0; std::array<std::uint8_t,8> id{};
		auto call=[&](const char* path,const std::uint8_t* bytes,std::size_t size){ ++peer.connection; return api.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(bytes),size}},peer,clock,yes,out.data(),out.size(),n); };
		auto prepare=[&](unsigned kind){ body.fill(0); imageWrite32(body.data(),f.store.revision()); body[4]=kind; CHECK(call("/api/v1/history-prepare",body.data(),body.size())==H::Ok && n==8); std::copy_n(out.begin(),8,id.begin()); api.responseComplete(peer.connection,true,5); };
		auto finish=[&](unsigned physical){ CHECK(coordinator.physical(physical,5)); CHECK(call("/api/v1/history-commit",id.data(),id.size())==H::Ok && n==1 && out[0]==1); CHECK(api.responseComplete(peer.connection,true,5)); for(unsigned i=0;i<110;++i){ api.advance(clock,yes,[](){return HistoryApplyEvidence{5,true,true};}); } CHECK(call("/api/v1/history-status",id.data(),id.size())==H::Ok && out[0]==2); };
		const auto ops=p.operations; prepare(7); CHECK(call("/api/v1/history-commit",id.data(),id.size())==H::Ok && out[0]!=1 && p.operations==ops);
		prepare(7); finish(1); CHECK(f.store.source()==S::CompactV2 && f.store.revision()==(old?1:2)); f.store.diagnostic(diagnostic); CHECK(diagnostic[4]==5);
		std::array<std::uint8_t,8> request{}; imageWrite32(request.data(),f.store.revision()); imageWrite32(request.data()+4,1); const char* path="/api/v1/history-image"; ++peer.connection;
		CHECK(reader.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(request.data()),request.size()}},peer,5,out.data(),out.size(),n)==H::Ok && n==out.size() && out[4]==2);
		CHECK(reader.permit(peer,5)); reader.responseComplete(peer.connection);
		ConfigPacket cap{}; cap[0]=1; cap[1]=23; imageWrite32(cap.data()+4,f.store.revision()); path="/api/v1/history-diagnostic"; ++peer.connection;
		CHECK(reader.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(cap.data()),cap.size()}},peer,5,out.data(),out.size(),n)==H::Ok && n==16 && imageRead32(out.data()+8)==f.store.usedBytes() && imageRead32(out.data()+12)==20192);
		CHECK(reader.permit(peer,5)); reader.responseComplete(peer.connection);
		cap[8]=1; CHECK(reader.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(cap.data()),cap.size()}},peer,5,out.data(),out.size(),n)==H::Invalid && !n);
		prepare(8); finish(2); CHECK(f.store.source()==S::LegacyV1); f.store.diagnostic(diagnostic); CHECK(diagnostic[4]==4);
	}
	Port blank; ApprovalFixture empty(blank); CHECK(empty.boot(blank)); ConfigPacket packet{}; empty.store.diagnostic(packet); CHECK(packet[4]==1 && packet[5]==3 && packet[6]==3 && packet[9]);
}
// 通常Managerでプロファイルを切り替え、KCHI全体と再起動後の設定を照合する。
// 実プロファイル復元後のMasterと実Slaveを半二重の模擬配線で接続する。
// GPIO・PIO・USBは対象外。右側の確認がない間は履歴の再適用を許可しない。
void verifySplitReboot(ApprovalFixture& f){
	SplitTestWire a,b; a.peer=&b; b.peer=&a;
	SplitBusMaster<KeysPerSide,SplitTestWire> master(a,KeysPerSide,12,2,8,24,60,7,true,true);
	SplitBusSlave<KeysPerSide,SplitTestWire> slave(b,2,12);
	Slave boot,restart; Slave* right=&boot;
	std::uint32_t now=0;
	bool held=true; unsigned downs=0,cancels=0,ups=0;
	const auto idle=[&](){
		return f.master.inputsReleased(now,master.remoteRawReleased(now,f.master.inputDebounceMs()));
	};
	const auto step=[&](){
		++now;
		master.step(now,[&](Event e){
			// Tap Danceは解放待ち状態も破棄するため、断線時は全キーへ順に取消が届く。
			if(e.cancel){ CHECK(!e.down && e.key==KeysPerSide+cancels && e.key<KeyCount); ++cancels; }
			else{ CHECK(e.key==KeysPerSide); if(e.down){ ++downs; }else{ ++ups; } }
			f.master.remote(e);
		},f.master.inputDebounceMs());
		f.scan(now); f.master.tick(now);
		std::size_t row=Rows;
		right->scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t col){ return held && !row && !col; },[](std::size_t){});
		slave.step(now,right->keys(),right->rawReleased(now),[&](std::uint8_t ms,std::uint32_t tick){ return right->configureInputDebounce(ms,tick); });
	};
	const auto run=[&](unsigned n){ while(n--){ step(); } };
	const auto drain=[&](){ while(f.master.reports().front()){ f.master.reports().pop(); } };
	const auto sync=[&](){
		for(unsigned n=0;n<150 && !idle();++n){ step(); }
		CHECK(idle() && right->inputDebounceMs()==5 && !master.remoteRawReleased(now,7));
	};
	InputExtensionsConfig other; other.debounceMs=7;
	const auto denied=[&](){
		CHECK(!idle() && !f.master.applyInputExtensions(other,Reserved,now,true,master.remoteRawReleased(now,f.master.inputDebounceMs())));
		CHECK(f.master.inputDebounceMs()==5);
	};
	// 起動時から押下中の右半分には設定を適用せず、古い応答を使わない。
	CHECK(f.master.inputDebounceMs()==5);
	run(90); denied(); CHECK(!downs && !boot.inputDebounceMs() && f.master.report()==Report{});
	held=false; sync();
	// 復元した右先頭の割当で押下・解放。未送信レポートが残る間も禁止。
	held=true; run(55); denied(); CHECK(downs==1 && f.master.report().keys[0]==9);
	held=false; run(55); CHECK(ups==1 && f.master.report()==Report{} && f.master.reports().front()); denied();
	drain(); sync();
	// 押下中の断線で一度だけ取消。無通信は解放の証拠にならない。
	held=true; run(55); CHECK(downs==2 && f.master.report().keys[0]==9);
	a.disconnected=b.disconnected=true; run(145); drain(); denied();
	CHECK(cancels==KeysPerSide && ups==1 && f.master.report()==Report{});
	// 右側を工場値に戻して再接続。押下中の設定変更を拒否し、解放後に再同期。
	right=&restart; a.disconnected=b.disconnected=false; run(90); denied();
	CHECK(!restart.inputDebounceMs() && downs==2 && cancels==KeysPerSide);
	held=false; sync(); held=true; run(55); CHECK(downs==3 && f.master.report().keys[0]==9);
	held=false; run(55); drain(); sync(); CHECK(ups==2 && cancels==KeysPerSide && f.master.report()==Report{});
}
void testManagerProfileReboot(){
	using H=ManagerHttpStatus; const auto yes=[](){return true;}; const auto clock=[](){return 5u;};
	Port flash; Approval::SaveImage first{},second{},actual{}; std::uint32_t profile=0,revision=0;
	{
		ApprovalFixture f(flash); CHECK(f.boot(flash)); f.scan(0); f.scan(5);
		CHECK(f.map.set(0,22,key(4)) && f.store.captureManagerSave(first));
		CHECK(f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved);
		ManagerAccess access({true,false,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coord(access,owner);
		CHECK(access.select(ManagerMode::Basic,true));
		ManagerHistoryWrite<Approval> writer(f.store,access,coord,BoardId); ManagerHttpHistory<Approval> api(writer,access,owner);
		ManagerHttpPeer peer{1,access.generation(),ManagerTransport::Http,true,1};
		std::array<std::uint8_t,8> id{}; std::array<std::uint8_t,16> reply{}; std::size_t written=0;
		const auto call=[&](const char* path,const std::uint8_t* bytes,std::size_t size){
			++peer.connection; return api.dispatch({true,{path,std::strlen(path)},{reinterpret_cast<const char*>(bytes),size}},peer,clock,yes,reply.data(),reply.size(),written);
		};
		std::uint64_t physical=0;
		const auto operation=[&](const char* path,const std::uint8_t* data,std::size_t bytes){
			const auto before=flash.operations; CHECK(call(path,data,bytes)==H::Ok && written==8 && flash.operations==before);
			std::copy_n(reply.begin(),id.size(),id.begin()); api.responseComplete(peer.connection,true,5);
			CHECK(coord.physical(++physical,5));
			CHECK(call("/api/v1/history-commit",id.data(),id.size())==H::Ok && written==1 && reply[0]==1);
			api.advance(clock,yes,[](){return HistoryApplyEvidence{5,true,true};});
			CHECK(flash.operations==before && api.responseComplete(peer.connection,true,5));
			for(unsigned i=0;i<110;++i){api.advance(clock,yes,[](){return HistoryApplyEvidence{5,true,true};});}
			CHECK(call("/api/v1/history-status",id.data(),id.size())==H::Ok && written==1 && reply[0]==2);
			CHECK(flash.operations>before && !coord.writeActive());
		};
		const auto edit=[&](std::uint8_t kind,std::uint32_t target,const char* name){
			std::array<std::uint8_t,48> body{}; imageWrite32(body.data(),f.store.revision());
			body[4]=kind; body[5]=std::strlen(name); imageWrite32(body.data()+8,target);
			std::copy_n(name,body[5],body.begin()+16);
			operation("/api/v1/history-prepare",body.data(),body.size());
		};
		edit(2,1,"Travel");
		ConfigPacket meta{},entry{}; imageWrite32(meta.data()+4,f.store.revision()); meta[8]=1;
		CHECK(f.store.entryDiagnostic(meta,entry)==0 && entry[14]==1);
		profile=imageRead32(entry.data()+10); CHECK(profile!=1 && profile);
		edit(3,profile,"");
		InputExtensionsConfig ext; ext.tappingTerm=240; ext.debounceMs=5; ext.tapOnPress=true;
		CHECK(f.master.applyInputExtensions(ext,Reserved,5,true,true) && f.map.set(0,22,key(9)));
		DanceEntry dance{1,0,{{key(20),{},{}},key(21),1}};
		std::array<std::uint8_t,1040> danceImage{}; const auto danceBytes=danceImageSize(f.map,1);
		CHECK(danceBytes<=danceImage.size() && saveDanceImage(f.map,BoardId,&dance,1,danceImage.data(),danceBytes));
		CHECK(f.master.applyDanceImage(f.map,danceImage.data(),danceBytes,5,true,true) && f.master.danceCount()==1);
		CHECK(f.store.captureManagerSave(second) && second!=first);
		operation("/api/v1/history-save-prepare-edit",second.data(),second.size());
		edit(3,1,""); CHECK(f.store.captureManagerSave(actual) && actual==first);
		edit(3,profile,""); CHECK(f.store.captureManagerSave(actual) && actual==second);
		revision=f.store.revision();
	}
	const auto before=flash.operations; ApprovalFixture reboot(flash); CHECK(reboot.boot(flash));
	CHECK(flash.operations==before && reboot.store.revision()==revision && reboot.store.captureManagerSave(actual) && actual==second);
	CHECK(reboot.master.danceCount()==1);
	ConfigPacket req{},entry{}; imageWrite32(req.data()+4,revision);
	// 保存形式に依存しないIDで現用行を識別し、名前も保持する。
	ConfigPacket diagnostic{}; reboot.store.diagnostic(diagnostic); CHECK(diagnostic[8]==2);
	bool found=false; for(std::uint8_t i=0;i<diagnostic[7]+diagnostic[8];++i){
		req[8]=i; CHECK(reboot.store.entryDiagnostic(req,entry)==0);
		if(imageRead32(entry.data()+10)==profile){ CHECK((entry[14]&3)==3 && entry[15]==6); CHECK(reboot.store.entryName(req,entry)==0 && std::memcmp(entry.data()+8,"Travel",6)==0); found=true; }
	}
	CHECK(found && flash.entries==flash.leaves);
	verifySplitReboot(reboot);
	CHECK(flash.operations==before && reboot.store.revision()==revision && reboot.store.captureManagerSave(actual) && actual==second);
}
// Chromiumのループバック試験専用。ネットワーク入口はPython側、Flash・物理入力・配送通知は模擬。
struct BrowserHistoryLink {
	std::uint8_t seed=0;
	bool ready(){ return true; }
	std::uint32_t clock(){ return 5; }
	bool random(std::uint8_t* out,std::size_t n){ std::fill_n(out,n,++seed); return true; }
	bool idle(std::uint32_t){ return true; }
	bool guard(){ return true; }
	HistoryApplyEvidence current(){ return {clock(),true,true}; }
};
struct BrowserHistoryFixture {
	using Page=ManagerHttpBasicConfigurationPage<BrowserHistoryLink>;
	ApprovalFixture f;
	HistoryCompleteRuntime::Legacy scratch{};
	HistoryCompleteRuntime runtime{f.master,f.map,scratch,Reserved};
	BrowserHistoryLink link;
	ManagerAccess access{{true,false,false}};
	ManagerOwnerSession owner{access};
	ManagerWriteCoordinator coord{access,owner};
	ManagerHttpSettingsService<HistoryCompleteRuntime,Approval,BrowserHistoryLink> service{runtime,scratch,f.store,link,BoardId,BoardId,access,owner,coord};
	Page page{access,link,service.configurationRoute(),service.historyRoute(),service.historyReadRoute()};
	int netif=0;
	std::string origin;
	ManagerHttpChannel<5120> channel;
	ManagerHttpExchange<5120,5120> exchange{channel};
	ManagerUsbHttp<5120,5120> usb{access,exchange,&netif};
	std::uint64_t connection=0,physical=0;
	BrowserHistoryFixture(Port& flash,const std::string& host):f(flash),origin("http://"+host),channel(access,host.c_str(),origin.c_str(),origin.c_str(),4096,[](void* p,std::uint64_t id){static_cast<BrowserHistoryFixture*>(p)->page.channelClosed(id);},this,true){
		CHECK(f.boot(flash)); f.scan(0); f.scan(5);
		CHECK(usb.syncLink(1,true) && access.select(ManagerMode::Basic,true));
	}
	std::string request(const std::string& raw){
		CHECK(!connection); const auto conn=usb.accept(&netif,1,ManagerTransport::Http,5); CHECK(conn);
		const auto status=usb.receive(conn,5,raw.data(),raw.size());
		if(status!=ManagerHttpResult::Ok){usb.disconnected(conn);return "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";}
		CHECK(usb.prepare(conn,[&](){return page.clock();},[&](std::uint8_t* b,std::size_t n){return page.random(b,n);},
			[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* token,char* b,std::size_t cap,std::size_t& n,ManagerHttpView* tail){return page.render(r,p,token,b,cap,n,tail);},
			[&](const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* b,std::size_t cap,std::size_t& n){return page.api(r,p,now,b,cap,n);}));
		using Result=ManagerUsbSendResult;
		std::string out;
		auto step=Result::Pending;
		for(unsigned i=0;i<4096 && step==Result::Pending;++i){step=usb.send(conn,5,[&](const ManagerHttpPeer& p){return page.permit(p);},[&](const char* b,std::size_t n){auto count=std::min<std::size_t>(n,137);out.append(b,count);return count;});}
		CHECK(step==Result::AwaitDelivery); connection=conn; return out;
	}
	void delivered(bool ok){
		if(!connection)return;
		if(ok){CHECK(usb.delivered(connection,5,[&](const ManagerHttpPeer& p){return page.permit(p);}));}
		else{usb.disconnected(connection);}
		page.responseComplete(connection,ok); connection=0;
		for(unsigned i=0;i<110;++i)service.advance();
	}
};
int browserHistoryFixture(const std::string& host){
	Port flash; seedLegacy(flash);
	auto f=std::make_unique<BrowserHistoryFixture>(flash,host);
	auto reply=[](const std::string& s){std::cout<<s.size()<<'\n';std::cout.write(s.data(),s.size());std::cout.flush();};
	for(std::string command;std::getline(std::cin,command);){
		if(command=="approve"){reply(f->coord.physical(++f->physical,5)?"ok":"none");}
		else if(command=="reboot"){CHECK(!f->connection);f=std::make_unique<BrowserHistoryFixture>(flash,host);reply("ok");}
		else if(command=="delivered" || command=="discarded"){f->delivered(command=="delivered");reply("");}
		else if(command=="operations"){reply(std::to_string(flash.operations));}
		else{
			CHECK(command.size()<7 && !command.empty() && command.find_first_not_of("0123456789")==std::string::npos);
			const auto n=std::stoul(command); CHECK(n>0 && n<=5120);std::string raw(n,'\0');
			CHECK(std::cin.read(&raw[0],n));reply(f->request(raw));
		}
	}
	return 0;
}

#if defined(KEYCORE_SS44_HISTORY_TEST_MBEDTLS)
// 合成Flashとブラウザだけを標準入出力で接続する。TLS・物理ボタンの動作や製品鍵発行の試験ではない。
int browserRestoreFixture(){
	using Purpose=HistoryTransferPurpose;
	constexpr std::uint64_t device=0x123456789abcdef0ull;
	Port p; ApprovalFixture f(p); CHECK(f.boot(p,device)); auto yes=[](){return true;};
	CHECK(f.map.set(0,22,key(4))); f.scan(0); f.scan(5); CHECK(f.store.beginSave(0,true,yes)==R::Pending && f.finish()==R::Saved);
	ManagerAccess access({true,true,false}); ManagerOwnerSession owner(access); ManagerWriteCoordinator coordinator(access,owner);
	ManagerHistoryRestoreBackupGuard<Approval> guard(f.store,access,owner,coordinator,device);
	ManagerHistoryBackupRestore<Approval> restore(f.store,access,coordinator,device);
	ManagerHistoryTransfer transfer(access,owner,coordinator,device); VaultMbedTlsAead aead;
	RestoreCryptoPort crypto; crypto.backupGuard=&guard; crypto.transfer=&transfer;
	std::uint32_t trust=1; crypto.transferTrust=&trust; crypto.transferTrustGeneration=trust;
	auto clock=[&](){return crypto.now;};
	ManagerHttpWholeHistoryRestore<Approval,RestoreCryptoPort> route(restore,access,owner,crypto);
	CHECK(access.select(ManagerMode::Secure,true)); ManagerHttpPeer peer{1,access.generation(),ManagerTransport::VerifiedHttps,true,1};
	auto login=owner.beginLogin(peer.channel,peer.transport,clock()); CHECK(login && owner.complete(peer.channel,login,true,clock()));
	crypto.expected={device,peer.channel,peer.generation,owner.sessionId(peer.channel,clock()),1,0,false};
	auto permit=[&](const ManagerHistoryRestoreContext& context){return crypto.transferAllowed(context) && context.revision==f.store.revision();};
	auto confirmed=[&](){return permit(crypto.expected) && crypto.restoreAllowed(crypto.expected);};
	auto send=[](const std::uint8_t* data,std::size_t n){ std::cout<<n<<'\n'; if(n){ std::cout.write(reinterpret_cast<const char*>(data),n); } std::cout.flush(); CHECK(std::cout); };
	auto ack=[&](){ send(nullptr,0); };
	mbedtls_entropy_context entropy; mbedtls_entropy_init(&entropy);
	mbedtls_ctr_drbg_context random; mbedtls_ctr_drbg_init(&random);
	CHECK(!mbedtls_ctr_drbg_seed(&random,mbedtls_entropy_func,&entropy,nullptr,0));
	struct GrantPort {
		ManagerHistoryRestoreBackupGuard<Approval>& guard; RestoreCryptoPort& crypto;
		mbedtls_ctr_drbg_context& drbg;
		std::uint32_t clock(){ return crypto.clock(); }
		bool random(std::uint8_t* out,std::size_t n){ return !mbedtls_ctr_drbg_random(&drbg,out,n); }
		bool approved(const ManagerHttpPeer& p,Purpose purpose,std::size_t n,ManagerHistoryRestoreContext& out){
			if(!guard.transferContext(p,purpose!=Purpose::Incoming,clock(),[&](){ return crypto.transferAllowed(crypto.expected); },out) ||
				!(out==crypto.expected)){ return false; }
			if(purpose==Purpose::PreviousHistory){ return !out.destination && n==ManagerHistoryTransfer::WholeBytes; }
			return purpose==Purpose::Incoming && crypto.restoreAllowed(out) && n==(out.whole?ManagerHistoryTransfer::WholeBytes:3152);
		}
	} grantPort{guard,crypto,random};
	ManagerHttpHistoryGrant<GrantPort> grant(transfer,grantPort);
	const ManagerHttpRoute routes[]={route.route(),grant.route()}; ManagerHttpRouter<2> router(access,routes);
	auto wholeImage=[&](){ Fixture boot(p); CHECK(boot.boot(p)==S::CompactV2); return boot.current; };
	const auto old=wholeImage();
	Approval::HistoryPayload scratch{}; static_assert(sizeof(scratch)==ManagerHistoryTransfer::WholeBytes,"KCH size");
	crypto.wholeScratch=&scratch; unsigned approved=0;
	std::string command;
	while(std::getline(std::cin,command)){
		const auto split=command.find(' '); CHECK(split!=std::string::npos && split<32 && command.size()<40);
		auto n=std::stoul(command.substr(split+1)); CHECK(n<=20272); command.resize(split);
		std::vector<std::uint8_t> data(n); if(n){ CHECK(std::cin.read(reinterpret_cast<char*>(data.data()),n)); }
		if(command=="session"){
			std::array<std::uint8_t,8> ids{}; imageWrite32(ids.data(),peer.generation); imageWrite32(ids.data()+4,crypto.expected.session); send(ids.data(),ids.size());
		}else if(command=="snapshot"){
			const auto image=wholeImage(); send(image.data(),image.size());
		}else if(command=="prior"){
			const auto a=guard.beginWhole(peer,f.store.revision(),crypto.expected.whole,clock());
			CHECK(a);
			ManagerHistoryRestoreContext ignored{}; CHECK(!grantPort.approved(peer,Purpose::PreviousHistory,scratch.size(),ignored));
			CHECK(owner.complete(peer.channel,a,true,clock()));
			CHECK(grantPort.approved(peer,Purpose::PreviousHistory,scratch.size(),ignored));
			crypto.trusted=false; CHECK(!grantPort.approved(peer,Purpose::PreviousHistory,scratch.size(),ignored) && !ignored.valid());
			crypto.trusted=true; CHECK(!grantPort.approved(peer,Purpose::PreviousHistory,scratch.size(),ignored));
			const auto renewed=guard.beginWhole(peer,f.store.revision(),crypto.expected.whole,clock());
			CHECK(renewed && owner.complete(peer.channel,renewed,true,clock())); ack();
		}else if(command=="prove" || command=="reject"){
			const auto ops=p.operations;
			bool ok=guard.verifyWhole(peer,clock,yes,[&](auto visit){
				return transfer.open(crypto.expected,Purpose::PreviousHistory,data.data(),data.size(),scratch,clock,permit,aead,visit);
			});
			CHECK(ok==(command=="prove") && confirmed()==ok && p.operations==ops);
			CHECK(std::all_of(scratch.begin(),scratch.end(),[](auto v){return !v;})); ack();
		}else if(command=="authenticate"){
			CHECK(n==4 && owner.complete(peer.channel,imageRead32(data.data()),true,clock())); ack();
		}else if(command=="physical"){
			CHECK(coordinator.physical(++approved,clock()));ack();
		}else if(command=="readback"){
			CHECK(f.store.revision()==2 && !restore.pending() && !coordinator.writeActive() && approved==1);
			Approval::CommittedEntry entry{};
			CHECK(f.store.readCommittedHistoryEntry({device,1,2},2,entry,yes));send(entry.data(),entry.size());
			crypto.expected.revision=2; crypto.expected.whole=true;
		}else if(command=="whole-result"){
			CHECK(f.store.revision()==3 && !restore.pending() && approved==2 && !coordinator.writeActive() && p.entries==p.leaves);
			auto restored=wholeImage(); imageWrite32(restored.data()+8,1); CHECK(restored==old);
			CHECK(std::all_of(scratch.begin(),scratch.end(),[](auto v){return !v;})); ack(); break;
		}else{
			const auto before=p.operations;
			CHECK(command=="grant" || command=="whole" || command=="prepare" || command=="auth-begin" || command=="cancel" || command=="commit" || command=="status");
			const std::string path="/api/v1/history-restore-"+command; ++peer.connection;
			std::array<std::uint8_t,832> out{}; std::size_t used=0;
			CHECK(router.dispatch({true,{path.data(),path.size()},{reinterpret_cast<const char*>(data.data()),data.size()}},peer,clock(),out.data(),out.size(),used)==ManagerHttpStatus::Ok);
			if(command!="status"){ CHECK(p.operations==before); }
			CHECK(router.permit(peer,clock())); send(out.data(),used);CHECK(router.responseComplete(peer.connection,true,clock()));
			mbedtls_platform_zeroize(out.data(),out.size());
			if(command=="commit"){ for(unsigned i=0;i<110 && restore.pending();++i){route.advance(yes);} }
		}
	}
	mbedtls_ctr_drbg_free(&random); mbedtls_entropy_free(&entropy);return f.store.revision()==3?0:1;
}
#endif

// PCの合成バックアップを実機用Codecで検証する。通常のホスト試験は維持する。
int verifyBackup(bool single){
	Keymap actions=defaultKeymap(); DynamicKeymap map(actions.data(),KeyCount,Layers); Codec codec(map,Reserved); InputExtensionsConfig scratch{};
	using Backup=HistoryCompactBackupEntry<Codec>; Backup::Bytes out{};
	if(single){
		Codec::Entry entry{};
		if(!std::cin.read(reinterpret_cast<char*>(out.data()),out.size()) || std::cin.peek()!=std::char_traits<char>::eof() || !Backup::decode(codec,BoardId,out,scratch,entry)){ return 1; }
	}else{
		Codec::Payload data{}; Codec::View view{};
		if(!std::cin.read(reinterpret_cast<char*>(data.data()),data.size()) || std::cin.peek()!=std::char_traits<char>::eof() || !codec.decode(BoardId,Geometry,data,scratch,view) || view.count<2 || !Backup::encode(codec,BoardId,Geometry,view,view.entries[1].info.id,scratch,out)){ return 1; }
	}
	std::cout.write(reinterpret_cast<const char*>(out.data()),out.size()); return std::cout?0:1;
}
int main(int argc,char** argv){
#if defined(KEYCORE_SS44_HISTORY_TEST_MBEDTLS)
	if(argc==2 && !std::strcmp(argv[1],"--restore-fixture")){return browserRestoreFixture();}
#endif
	if(argc==3 && !std::strcmp(argv[1],"--browser-fixture")){ return browserHistoryFixture(argv[2]); } if(argc==2){ if(!std::strcmp(argv[1],"single")){ return verifyBackup(true); } if(!std::strcmp(argv[1],"whole")){ return verifyBackup(false); } return 2; } if(argc!=1){ return 2; } testPort(); testCommitLeaveFailure(); testDowngrade(); testInitialize(); testReservationExpansion(); testApprovalStore(); testFullHistorySave(); testManagerSaveImage(); testCompleteTransaction(); testSplitHttp(); testCompactHistoryManager(); testDeviceAndHistoryRead(); testCompactBackup(); testRestoreBackupGuard(); testRestoreWholeBackupGuard(); testCompactImport(); testImportPowerLoss(); testFormatPowerLoss(); testTornHistoryWrite(); testTornFirstCommit(); testManagerRestore(); testWholeRestoreBoundaries(); testRestoreHttp(); testManagerFormat(); testManagerProfileReboot(); std::cout<<"compact history port PASS\n"; }
