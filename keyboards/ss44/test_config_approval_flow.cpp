#include "config_approval_flow.hpp"
#include "local_capture.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using S=SaveState;
using R=SaveReadiness;
struct MasterFixture {
	LocalCapture<22> capture;
	LocalPhysicalInput<22> physical;
	std::array<Debounce,22> states{};
	std::uint32_t mask=0,normal=0;
	void requestLocalCapture(std::uint32_t value){ physical.reset(); mask=value; capture.request(value); }
	void scan(std::uint32_t now,std::uint32_t raw){
		capture.begin(now);
		for(unsigned i=0;i<states.size();++i){ const auto bit=1u<<i; if(states[i].update((raw&bit)!=0,now,5) && capture.forward({i,states[i].stable,now})){ if(states[i].stable){ normal|=bit; }else{ normal&=~bit; } } }
		physical.capture(now,states); LocalPhysicalSample sample; CHECK(physical.take(sample)); if(capture.finish(sample)){ physical.capture(now,states); }
	}
	bool takeLocalPhysical(std::uint32_t now,LocalPhysicalSample& out){ out={}; LocalPhysicalSample sample; if(!physical.take(sample) || now-sample.now>5){ return false; } out=sample; return true; }
};
struct Flash {
	std::array<std::array<std::uint8_t,4096>,2> bytes{};
	unsigned writes=0;
	Flash(){ for(auto& slot:bytes){ slot.fill(0xff); } }
	bool read(unsigned slot,std::size_t off,std::uint8_t* out,std::size_t n){ CHECK(slot<2 && off+n<=4096); std::copy_n(bytes[slot].data()+off,n,out); return true; }
	bool erase(unsigned slot){ CHECK(slot<2); bytes[slot].fill(0xff); ++writes; return true; }
	bool program(unsigned slot,std::size_t off,const std::uint8_t* in,std::size_t n){ CHECK(slot<2 && off+n<=4096 && n==256); for(std::size_t i=0;i<n;++i){ CHECK(bytes[slot][off+i]==0xff); bytes[slot][off+i]=in[i]; } ++writes; return true; }
};
struct Store {
	KeymapStore<4,256,Flash> store;
	explicit Store(Flash& f):store(f,7){}
	bool stagedPending() const{ return store.pending(); }
	StagedStoreResult stagedState() const{ return store.stagedState(); }
	void abortStagedSave(){ store.abortSave(); }
	template<class Guard> StagedStoreResult beginStagedSave(const DynamicKeymap& m,bool allowed,bool idle,Guard g){ if(!g()){ return StagedStoreResult::Denied; } return store.beginSave(m,allowed,idle); }
	template<class Guard> StagedStoreResult advanceStagedSave(const DynamicKeymap& m,Guard g){ return store.advanceSave(m,g); }
};
struct Fixture {
	MasterFixture master; Flash flash; Store store{flash}; Action a[4]{},b[4]{}; DynamicKeymap map{a,2,2},restored{b,2,2};
	ConfigApprovalFlow<MasterFixture,4,Store> flow{master,map,store,7,{ConfigGestureKind::Chord,3,0,150},0x3fffffu,1000};
	ApprovedSaveEvidence e{{1,1,true},0,R::Ready,false};
	Fixture(){ CHECK(map.set(1,1,key(4)) && store.store.save(map,true,true)==StoreResult::Ok); CHECK(map.set(1,1,key(9))); }
	bool scan(std::uint32_t raw){ flow.beforeScan(e); master.scan(e.now,raw); const bool accepted=flow.afterScan(e); e.now+=5; return accepted; }
	void repeat(std::uint32_t raw,unsigned count){ for(unsigned i=0;i<count;++i){ CHECK(!scan(raw)); } }
	void gesture(){ repeat(0,7); CHECK(!scan(3)); CHECK(scan(3)); }
	void session(){ CHECK(flow.beginSession(e)); gesture(); CHECK(flow.sessionAllowed(e) && !flow.waiting() && !master.mask); repeat(0,3); }
	S step(){ return flow.step([&](){ return e; }); }
	void restore(unsigned usage){ KeymapStore<4,256,Flash> reader(flash,7); CHECK(reader.restore(restored) && b[3].usage==usage); }
};
void testFlow(){
	Fixture f; CHECK(!f.master.mask && f.flow.requestSave(f.e)==S::Denied); f.repeat(3,10); CHECK(f.master.normal==3 && !f.flow.sessionAllowed(f.e));
	CHECK(f.flow.beginSession(f.e) && !f.flow.beginSession(f.e)); f.repeat(3,10); CHECK(f.master.normal==3 && !f.flow.sessionAllowed(f.e)); f.gesture(); CHECK(!f.master.normal && !f.master.mask && f.flow.sessionAllowed(f.e)); f.repeat(0,3);
	f.e.transactionActive=true; CHECK(f.flow.mayEdit(f.e) && f.flow.requestSave(f.e)==S::Busy); f.e.transactionActive=false; CHECK(f.flow.mayEdit(f.e)); CHECK(f.flow.requestSave(f.e)==S::Pending && f.flow.waiting() && !f.flow.mayEdit(f.e)); const auto writes=f.flash.writes; CHECK(f.step()==S::Pending && f.flash.writes==writes);
	f.e.readiness=R::Waiting; f.gesture(); CHECK(!f.flow.waiting() && !f.master.mask && !f.master.normal); CHECK(f.step()==S::Pending && f.flash.writes==writes); f.repeat(0,3);
	f.e.readiness=R::Ready; CHECK(f.step()==S::Pending && f.step()==S::Pending && f.flash.writes==writes+1);
	f.e.readiness=R::Waiting; f.e.now+=100; CHECK(f.step()==S::Pending && f.flash.writes==writes+1); f.restore(4);
	f.e.readiness=R::Ready; CHECK(f.step()==S::Pending && f.step()==S::Saved); f.restore(9); CHECK(!f.master.mask && f.flow.mayEdit(f.e));
}
void testCancel(){
	for(unsigned i=0;i<4;++i){ Fixture f; CHECK(f.flow.beginSession(f.e)); f.repeat(0,7); CHECK(!f.scan(3)); if(i==0){ ++f.e.context.usb; } if(i==1){ ++f.e.context.mode; } if(i==2){ f.e.context.eligible=false; } if(i==3){ f.e.now+=1000; } f.repeat(3,20); CHECK(!f.flow.waiting() && !f.master.mask && !f.flow.sessionAllowed(f.e)); f.repeat(0,3); }
	for(unsigned i=0;i<4;++i){ Fixture f; f.session(); CHECK(f.flow.requestSave(f.e)==S::Pending); f.repeat(0,7); CHECK(!f.scan(3)); if(i==0){ f.e.context.eligible=false; } if(i==1){ ++f.e.context.usb; } if(i==2){ f.e.now+=30000; } if(i==3){ CHECK(f.map.set(1,1,key(10))); } f.repeat(3,5); CHECK(!f.flow.waiting() && !f.master.mask && f.flow.state()!=S::Pending); f.restore(4); }
}
void testClock(){
	Fixture f; CHECK(f.flow.beginSession(f.e)); f.repeat(0,7); CHECK(!f.scan(3));
	f.flow.beforeScan(f.e); f.master.scan(f.e.now,3); f.e.now+=6; CHECK(!f.flow.afterScan(f.e)); f.repeat(3,10); CHECK(!f.flow.sessionAllowed(f.e));
	auto delayed=[&](std::uint32_t raw){ f.flow.beforeScan(f.e); f.master.scan(f.e.now,raw); f.e.now+=2; const bool accepted=f.flow.afterScan(f.e); f.e.now+=3; return accepted; };
	for(unsigned i=0;i<7;++i){ CHECK(!delayed(0)); } CHECK(!delayed(3)); CHECK(delayed(3) && f.flow.mayEdit(f.e));
}
void testMissingScan(){
	Fixture f; CHECK(f.flow.beginSession(f.e)); f.repeat(0,7); CHECK(!f.scan(3)); f.flow.beforeScan(f.e); f.master.scan(f.e.now,3); f.flow.beforeScan(f.e); CHECK(!f.flow.afterScan(f.e)); CHECK(!f.flow.afterScan(f.e)); f.e.now+=5; f.repeat(3,20); CHECK(!f.flow.sessionAllowed(f.e)); f.gesture(); CHECK(f.flow.sessionAllowed(f.e));
}
int main(){ testFlow(); testCancel(); testClock(); testMissingScan(); std::cout<<"SS44 configuration approval flow tests PASS\n"; }
