#include <history_store.hpp>
#include <history_kckm_validator.hpp>
#include <history_snapshot_resize.hpp>
#include <history_manager.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Snapshot=HistorySnapshot<896,8>;
struct Flash {
	std::array<std::array<std::uint8_t,8192>,2> slots{};
	std::size_t budget=1000000,operations=0;
	bool readable=true;
	Flash(){ for(auto& s:slots){ s.fill(0xff); } }
	bool read(unsigned s,std::size_t off,std::uint8_t* p,std::size_t n){ if(!readable || s>=2 || off>8192 || n>8192-off){ return false; } std::copy_n(slots[s].begin()+off,n,p); return true; }
	bool eraseSector(unsigned s,std::size_t off){ CHECK(s<2 && off%4096==0 && off<=4096); ++operations; for(std::size_t i=off;i<off+4096;++i){ if(!budget){ return false; } --budget; slots[s][i]=0xff; } return true; }
	bool erase(unsigned s){ return eraseSector(s,0); }
	bool program(unsigned s,std::size_t off,const std::uint8_t* p,std::size_t n){ CHECK(s<2 && off%256==0 && n==256 && off<=8192-n); ++operations; for(std::size_t i=0;i<n;++i){ if(!budget){ return false; } --budget; CHECK((slots[s][off+i]&p[i])==p[i]); slots[s][off+i]&=p[i]; } return true; }
};
// 旧データの読み取りしか提供しない。
struct LegacyRead { Flash& flash; bool read(unsigned s,std::size_t off,std::uint8_t* p,std::size_t n){ return flash.read(s,off,p,n); } };
using Store=HistoryStore<Snapshot,256,4096,Flash>;
using R=HistoryStoreResult;
const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
void testStore(){
	std::array<Action,220> actions{}; actions[0]=key(4); DynamicKeymap map(actions.data(),44,5); HistoryKckmValidator validator(map);
	Store::LegacyJournal legacyJournal; Snapshot::Image legacy{}; CHECK(saveKeymap(map,42,legacy.data(),legacy.size()));
	CHECK(validator(42,legacy.data(),legacy.size())); CHECK(!validator(43,legacy.data(),legacy.size()));
	auto corrupt=legacy; corrupt[12]=1; imageWrite32(corrupt.data()+892,keymapCrc(corrupt.data(),892)); CHECK(!validator(42,corrupt.data(),corrupt.size())); CHECK(actions[0].usage==4);
	Flash old; CHECK(legacyJournal.save(old,legacy)); const auto oldSlots=old.slots; LegacyRead oldRead{old};
	Flash flash; Store store(flash); Snapshot scratch; Snapshot::Payload current{},candidate{};
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	CHECK(Store::bankBytes()==8192);
	CHECK(store.beginMigration(legacyJournal,oldRead,scratch,42,{3,3},g,validator,no)==R::Denied);
	CHECK(store.beginMigration(legacyJournal,oldRead,scratch,42,{3,3},g,validator,yes)==R::Pending && flash.operations==0);
	CHECK(store.advance(yes)==R::Pending && flash.operations==1); CHECK(store.advance(no)==R::Aborted); CHECK(!store.load(scratch,42,g,validator));
	CHECK(store.beginMigration(legacyJournal,oldRead,scratch,42,{3,3},g,validator,yes)==R::Pending);
	while(store.pending()){ const auto before=flash.operations; store.advance(yes); CHECK(flash.operations==before+1); }
	CHECK(store.state()==R::Saved && store.load(scratch,42,g,validator) && scratch.count==1 && scratch.entries[0].image==legacy);
	CHECK(old.slots==oldSlots); CHECK(store.beginMigration(legacyJournal,oldRead,scratch,42,{3,3},g,validator,yes)==R::Conflict);
	CHECK(scratch.encode(current,42,g,validator));
	HistorySnapshotResize<Snapshot> resize; HistoryResizeContext context{99,1,1};
	CHECK(resize.prepare(current,scratch,42,context,g,{4,3},nullptr,0,validator)==HistorySnapshotResizeStatus::AwaitingConfirmation);
	CHECK(resize.confirm(current,scratch,42,context,g,{4,3},nullptr,0,resize.pendingId(),true,candidate,validator)==HistorySnapshotResizeStatus::Ready);
	CHECK(store.beginUpdate(candidate,current,scratch,42,g,validator,yes)==R::Conflict);
	CHECK(store.beginUpdate(current,candidate,scratch,42,g,validator,no)==R::Denied);
	const auto baseline=flash;
	// 全操作境界で再起動し、旧確定画像または新確定画像だけが復元されることを確認する。
	for(unsigned n=0;n<=34;++n){
		auto trial=baseline; Store writer(trial); CHECK(writer.beginUpdate(current,candidate,scratch,42,g,validator,yes)==R::Pending);
		for(unsigned i=0;i<n && writer.pending();++i){ const auto before=trial.operations; writer.advance(yes); CHECK(trial.operations==before+1); }
		Store reboot(trial); CHECK(reboot.load(scratch,42,g,validator)); Snapshot::Payload actual{}; CHECK(scratch.encode(actual,42,g,validator)); CHECK(actual==current || actual==candidate);
		if(writer.state()==R::Saved){ CHECK(actual==candidate); }else{ CHECK(actual==current); }
	}
	// コミットページの途中で障害を発生させる。結果不確定は再予約を禁止する。
	auto trial=baseline; Store writer(trial); CHECK(writer.beginUpdate(current,candidate,scratch,42,g,validator,yes)==R::Pending);
	for(unsigned i=0;i<33;++i){ CHECK(writer.advance(yes)==R::Pending); }
	trial.budget=4; CHECK(writer.advance(yes)==R::CommitUncertain); CHECK(writer.beginUpdate(current,candidate,scratch,42,g,validator,yes)==R::Conflict);
	Store reboot(trial); CHECK(reboot.load(scratch,42,g,validator) && scratch.revision==2);
	CHECK(store.beginUpdate(current,candidate,scratch,42,g,validator,yes)==R::Pending); while(store.pending()){ store.advance(yes); } CHECK(store.state()==R::Saved);
	CHECK(store.load(scratch,42,g,validator) && scratch.limits.history==4 && old.slots==oldSlots);
	CHECK(store.beginUpdate(candidate,candidate,scratch,42,g,validator,yes)==R::Unchanged);
}
void testManager(){
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); HistoryKckmValidator validator(map);
	Store::LegacyJournal oldJournal; Flash old,flash; LegacyRead oldRead{old}; Snapshot::Image legacy{}; Snapshot scratch; Snapshot::Payload image{},candidate{};
	CHECK(saveKeymap(map,42,legacy.data(),legacy.size()) && oldJournal.save(old,legacy)); Store store(flash);
	auto yes=[](){ return true; }; auto no=[](){ return false; };
	CHECK(store.beginMigration(oldJournal,oldRead,scratch,42,{3,3},g,validator,yes)==R::Pending); while(store.pending()){ store.advance(yes); }
	HistoryManagerResize<Snapshot,Store> manager(store); HistoryManagerView<Snapshot> view;
	const HistoryResizeContext ctx{1,2,1}; using S=HistorySnapshotResizeStatus;
	CHECK(!manager.prepare(scratch,image,42,ctx,g,{1,1},nullptr,0,view,validator,no) && !view.proposal && !view.count);
	CHECK(manager.prepare(scratch,image,42,ctx,g,{3,3},nullptr,0,view,validator,yes) && view.status==S::Unchanged && view.capacity.plan.current.requiredBytes==16384);
	CHECK(manager.prepare(scratch,image,42,ctx,g,{10,3},nullptr,0,view,validator,yes) && view.status==S::CapacityExceeded && view.capacity.fixedLimitExceeded && !view.proposal);
	CHECK(manager.prepare(scratch,image,42,ctx,g,{1,1},nullptr,0,view,validator,yes) && view.status==S::AwaitingConfirmation && view.capacity.fixedBytes==16384 && view.capacity.deltaKnown && view.capacity.minimumDeltaBytes==-8192 && view.count==1 && !view.entries[0].removable());
	CHECK(manager.confirm(scratch,image,candidate,42,ctx,g,{1,1},nullptr,0,view.proposal,true,validator,no)==R::Denied);
	CHECK(manager.confirm(scratch,image,candidate,42,ctx,g,{1,1},nullptr,0,view.proposal,true,validator,yes)==R::Conflict);
	CHECK(manager.prepare(scratch,image,42,ctx,g,{1,1},nullptr,0,view,validator,yes));
	CHECK(manager.confirm(scratch,image,candidate,42,ctx,g,{1,1},nullptr,0,view.proposal,false,validator,yes)==R::Conflict);
	CHECK(manager.prepare(scratch,image,42,ctx,g,{1,1},nullptr,0,view,validator,yes));
	CHECK(manager.confirm(scratch,image,candidate,42,ctx,g,{1,1},nullptr,0,view.proposal,true,validator,yes)==R::Pending); CHECK(store.advance(no)==R::Aborted);
	CHECK(store.load(scratch,42,g,validator) && scratch.revision==1);
	CHECK(manager.prepare(scratch,image,42,ctx,g,{1,1},nullptr,0,view,validator,yes));
	CHECK(manager.confirm(scratch,image,candidate,42,ctx,g,{1,1},nullptr,0,view.proposal,true,validator,yes)==R::Pending); while(store.pending()){ store.advance(yes); }
	CHECK(store.load(scratch,42,g,validator) && scratch.revision==2 && scratch.limits.history==1 && scratch.limits.profiles==1);
}
int main(){ testStore(); testManager(); std::cout<<"history store tests PASS\n"; }
