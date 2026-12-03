#include <approved_staged_save.hpp>
#include <dance_save_target.hpp>
#include <dance_table.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=SaveState;
using R=SaveReadiness;
struct Store {
	DanceTable<32> dance;
	bool pending=false,failExport=false,corruptExport=false;
	unsigned begins=0,writes=0,aborts=0;
	StagedStoreResult state=StagedStoreResult::Idle;
	std::size_t danceCount() const{ return dance.count(); }
	bool exportDanceImage(const DynamicKeymap& m,std::uint8_t* out,std::size_t n) const{ if(failExport || !dance.save(m,7,out,n)){ return false; } if(corruptExport){ out[n-1]^=1; } return true; }
	bool matchesDanceImage(const DynamicKeymap& m,const std::uint8_t* in,std::size_t n) const{ return dance.matchesCaptured(m,7,in,n); }
	bool stagedPending() const{ return pending; }
	StagedStoreResult stagedState() const{ return state; }
	void abortStagedSave(){ if(pending){ pending=false; ++aborts; state=StagedStoreResult::Aborted; } }
	template<class Guard> StagedStoreResult beginStagedSave(const DynamicKeymap&,bool allowed,bool idle,Guard guard){ ++begins; if(!allowed || !idle || !guard()){ return state=StagedStoreResult::Denied; } pending=true; return state=StagedStoreResult::Pending; }
	template<class Guard> StagedStoreResult advanceStagedSave(const DynamicKeymap&,Guard guard){ if(!pending || !guard()){ abortStagedSave(); return state=StagedStoreResult::Denied; } if(++writes==3){ pending=false; return state=StagedStoreResult::Saved; } return state=StagedStoreResult::Pending; }
};
struct Fixture {
	Store store; Action actions[220]{}; DynamicKeymap map{actions,44,5};
	ConfigPhysicalController controller{{ConfigGestureKind::Chord,3,0,150},3};
	ApprovedStagedSave<220,Store,DanceSaveTarget<32>> save{map,store,7,1000,controller};
	ApprovedSaveEvidence e{{1,1,true},0,R::Ready,false};
	void gesture(){ for(unsigned i=0;i<5;++i){ CHECK(!controller.sample(e.context,0,0,e.now)); e.now+=5; } CHECK(controller.sample(e.context,3,3,e.now)); e.now+=5; }
	void set(unsigned value,unsigned count=1){ std::array<DanceEntry,32> entries{}; std::array<std::uint8_t,1040> bytes{}; for(unsigned i=0;i<count;++i){ entries[i]={static_cast<std::uint16_t>(i),0,{{key(static_cast<std::uint8_t>(value)),{},{}},key(21),1}}; } const auto size=danceImageSize(map,count); CHECK(saveDanceImage(map,7,entries.data(),count,bytes.data(),size)); CHECK(store.dance.apply(map,7,bytes.data(),size,true,true)); }
	void request(){ gesture(); CHECK(save.request(e)==S::Pending); }
	void approve(){ gesture(); CHECK(controller.saveState()==ConfigSaveApproval::Approved); }
	S step(){ return save.step([&](){ return e; }); }
};
void testReservation(){
	for(unsigned count: {0u,1u,32u}){ Fixture f; f.set(20,count); f.request(); const auto target=f.save.target(); CHECK(target && f.step()==S::Pending && f.store.begins==0); f.approve(); CHECK(f.step()==S::Pending && f.store.begins==1); CHECK(f.save.permitted(f.e,target)); CHECK(f.step()==S::Pending); f.e.readiness=R::Waiting; CHECK(f.step()==S::Pending && f.store.writes==1); f.e.readiness=R::Ready; CHECK(f.step()==S::Pending && f.step()==S::Saved && f.store.writes==3); }
	for(unsigned i=0;i<4;++i){ Fixture f; f.set(20); f.request(); if(i>=2){ f.approve(); CHECK(f.step()==S::Pending && f.step()==S::Pending); } const auto writes=f.store.writes; const auto target=f.save.target(); if(i%2){ f.set(20,0); }else{ f.set(22); } CHECK(!f.save.permitted(f.e,target)); CHECK(f.step()==S::Conflict && !f.save.target() && !f.store.stagedPending() && f.store.writes==writes); }
	Fixture f; f.set(20); f.request(); f.set(22); CHECK(f.save.request(f.e)==S::Busy); CHECK(f.step()==S::Conflict && f.store.begins==0);
}
void testRejectedCapture(){
	for(unsigned i=0;i<2;++i){ Fixture f; f.set(20); f.gesture(); f.store.failExport=i==0; f.store.corruptExport=i==1; CHECK(f.save.request(f.e)==S::Invalid && !f.save.target() && f.store.begins==0); }
	Fixture f; f.set(20,32); DanceSaveTarget<1> small(7); CHECK(!small.capture(f.map,f.store) && !small.matches(f.map,f.store));
	DanceSaveTarget<32> wrongBoard(8); CHECK(!wrongBoard.capture(f.map,f.store) && !wrongBoard.matches(f.map,f.store));
}
void testGuard(){
	Fixture f; f.set(20); StagedDeferredSave<220,Store,DanceSaveTarget<32>> save(f.map,f.store,7,1000);
	CHECK(save.request(1,0,true,true,false)==S::Pending);
	CHECK(save.stepChecked(1,1,true,true,false,[](){ return true; })==S::Pending);
	CHECK(save.stepChecked(1,2,true,true,false,[&](){ f.set(22); return true; })==S::Denied && f.store.writes==0 && !f.store.pending);
}
int main(){ testReservation(); testRejectedCapture(); testGuard(); std::cout<<"Dance save target PASS\n"; }
