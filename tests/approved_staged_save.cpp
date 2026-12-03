#include <approved_staged_save.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=SaveState;
using R=SaveReadiness;
struct Flash {
	std::array<std::array<std::uint8_t,4096>,2> bytes{};
	unsigned writes=0;
	bool uncertain=false;
	Flash(){ for(auto& slot:bytes){ slot.fill(0xff); } }
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){ CHECK(slot<2 && off+n<=4096); std::copy_n(bytes[slot].data()+off,n,out); return true; }
	bool erase(unsigned slot){ CHECK(slot<2); bytes[slot].fill(0xff); ++writes; return true; }
	bool program(unsigned slot,std::size_t off,const std::uint8_t* in,std::size_t n){ CHECK(slot<2 && off+n<=4096 && n==256); for(std::size_t i=0;i<n;++i){ CHECK(bytes[slot][off+i]==0xff); bytes[slot][off+i]=in[i]; } ++writes; return !(uncertain && off==1024); }
};
// 実ジャーナルを使用する。排他取得後の証拠再検査は模擬Storeで行う。
struct Store {
	KeymapStore<220,256,Flash> store;
	unsigned begins=0;
	explicit Store(Flash& f):store(f,7){}
	bool stagedPending() const{ return store.pending(); }
	StagedStoreResult stagedState() const{ return store.stagedState(); }
	void abortStagedSave(){ store.abortSave(); }
	template<class Guard> StagedStoreResult beginStagedSave(const DynamicKeymap& m,bool allowed,bool idle,Guard g){ ++begins; if(!g()){ return StagedStoreResult::Denied; } return store.beginSave(m,allowed,idle); }
	template<class Guard> StagedStoreResult advanceStagedSave(const DynamicKeymap& m,Guard g){ return store.advanceSave(m,g); }
};
struct Fixture {
	Flash flash; Store store{flash}; Action a[220]{},b[220]{}; DynamicKeymap map{a,44,5}, restored{b,44,5};
	ConfigPhysicalController controller{{ConfigGestureKind::Chord,3,0,150},3};
	ApprovedStagedSave<220,Store> save{map,store,7,1000,controller};
	ApprovedSaveEvidence e{{1,1,true},0,R::Ready,false};
	Fixture(){ CHECK(map.set(4,43,key(4)) && store.store.save(map,true,true)==StoreResult::Ok); CHECK(map.set(4,43,key(9))); }
	void gesture(){ for(unsigned i=0;i<5;++i){ CHECK(!controller.sample(e.context,0,0,e.now)); e.now+=5; } CHECK(controller.sample(e.context,3,3,e.now)); e.now+=5; }
	void request(){ gesture(); CHECK(save.request(e)==S::Pending); }
	void approve(){ gesture(); CHECK(controller.saveState()==ConfigSaveApproval::Approved); }
	S step(){ return save.step([&](){ return e; }); }
	void old(unsigned usage=4){ KeymapStore<220,256,Flash> reader(flash,7); CHECK(reader.restore(restored) && b[219].usage==usage); }
};
void testWait(){
	Fixture f; CHECK(f.save.request(f.e)==S::Denied); f.request(); const auto id=f.save.target(); const auto writes=f.flash.writes;
	CHECK(id && f.step()==S::Pending && f.store.begins==0 && f.flash.writes==writes);
	f.approve(); f.e.readiness=R::Waiting; CHECK(f.step()==S::Pending && f.store.begins==0);
	f.e.readiness=R::Ready; CHECK(f.step()==S::Pending && f.store.begins==1); CHECK(f.step()==S::Pending && f.flash.writes==writes+1);
	f.e.readiness=R::Waiting; f.e.now+=100; CHECK(f.step()==S::Pending && f.flash.writes==writes+1 && f.save.target()==id && f.store.stagedPending()); CHECK(!f.save.permitted(f.e,id)); f.old();
	f.e.readiness=R::Ready; CHECK(!f.save.permitted(f.e,id+1)); for(unsigned i=0;i<4;++i){ CHECK(f.step()==S::Pending); }
	CHECK(f.step()==S::Saved && !f.save.target() && f.controller.saveState()==ConfigSaveApproval::None); f.old(9);
	CHECK(f.save.request(f.e)==S::Pending && f.save.target()>id && !f.save.permitted(f.e,id)); f.save.reset();
}
void testCancel(){
	for(unsigned i=0;i<7;++i){ Fixture f; f.request(); f.approve(); CHECK(f.step()==S::Pending && f.step()==S::Pending); const auto writes=f.flash.writes; f.e.readiness=R::Waiting;
		if(i==0){ CHECK(f.map.set(4,43,key(10))); }
		if(i==1){ ++f.e.context.usb; }
		if(i==2){ ++f.e.context.mode; }
		if(i==3){ f.e.context.eligible=false; }
		if(i==4){ f.e.now+=1000; }
		if(i==5){ f.e.transactionActive=true; }
		if(i==6){ f.e.readiness=R::Cancel; }
		CHECK(f.step()!=S::Pending && !f.save.target() && !f.store.stagedPending() && f.flash.writes==writes); f.old();
	}
	Fixture f; f.request(); f.approve(); CHECK(f.step()==S::Pending); const auto writes=f.flash.writes; unsigned calls=0;
	CHECK(f.save.step([&](){ auto e=f.e; if(++calls>1){ e.context.eligible=false; } return e; })==S::Denied && f.flash.writes==writes); f.old();
}
void testUncertain(){
	Fixture f; f.request(); f.approve(); for(unsigned i=0;i<6;++i){ CHECK(f.step()==S::Pending); } f.flash.uncertain=true;
	CHECK(f.step()==S::CommitUncertain); const auto writes=f.flash.writes; f.save.reset(); CHECK(f.save.state()==S::CommitUncertain); f.gesture(); CHECK(f.save.request(f.e)==S::CommitUncertain && f.flash.writes==writes); f.old(9);
}
int main(){ testWait(); testCancel(); testUncertain(); std::cout<<"approved staged save tests PASS\n"; }
