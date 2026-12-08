#include "oath_local_capture.hpp"
#include "oath_scan.hpp"
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// 実デバウンス・捕捉器を使用し、Masterの論理出力・解放判定を模擬する。
struct MasterFixture {
	OathLocalCapture<KeysPerSide> capture;
	LocalPhysicalInput<KeysPerSide> physical;
	std::array<Debounce,KeysPerSide> states{};
	std::vector<Event> forwarded;
	std::uint32_t now=0,raw=0,quietSince=0;
	unsigned layer=0;
	bool logical=true,quiet=false;
	unsigned oathLayer() const{ return layer; }
	bool oathLogicalIdle() const{ return logical; }
	bool requestOathCapture(std::uint32_t mask){ physical.reset(); return capture.requestOath(mask); }
	bool oathCaptureActive(std::uint32_t mask) const{ return mask && capture.oathMask()==mask; }
	bool takeOathPhysical(std::uint32_t current,LocalPhysicalSample& s){ return capture.oathMask() && physical.take(s) && current-s.now<=5u; }
	bool inputsReleased(std::uint32_t current,bool remote) const{ return logical && remote && quiet && current-quietSince>=5u; }
	void scan(){
		capture.begin(now);
		for(unsigned i=0;i<KeysPerSide;++i){ if(states[i].update((raw&(1u<<i))!=0,now,5) && capture.forward({i,states[i].stable,now})){ forwarded.push_back({i,states[i].stable,now}); } }
		physical.capture(now,states); LocalPhysicalSample s; CHECK(physical.take(s));
		if(capture.finish(s)){ physical.capture(now,states); }
		if(s.raw||s.stable){ quiet=false; }else if(!quiet){ quiet=true; quietSince=now; }
	}
};
struct Session { bool held=false; bool blocked() const{ return held; } };
// 実物理選択状態機械と、配送中の排他を使用する模擬サービス。
struct Service {
	OathPhysicalTrigger trigger;
	MasterFixture& master;
	bool available=true,drain=false,pressReady=false;
	std::uint64_t lease=1,selected=0;
	unsigned queued=0;
	bool physicalHidAvailable(){ return available; }
	void cancelPhysicalInput(){ trigger.cancel(); }
	template<class B,class S,class U,class L,class E,class R> bool samplePhysicalHid(const B& b,std::uint64_t pressed,S& s,U usb,L layer,E eligible,R ready){
		const auto result=trigger.sample(b,{usb(),lease,b.generation(),layer(),1,1},pressed,master.now,eligible(),ready());
		if(!result.id){ return false; } selected=result.id; ++queued; s.held=true; return true;
	}
	template<class S,class U,class B,class L,class E,class R> void tickHid(S& s,U,const B&,L,E eligible,R ready){ if(s.held && !eligible()){ drain=true; } pressReady=s.held && !drain && ready(); }
};
struct Fixture {
	MasterFixture master;
	Service service{OathPhysicalTrigger{},master};
	Session session;
	OathKeyBindings<4> bindings;
	OathScan scan;
	bool eligible=true,remote=true,waiting=false;
	std::uint32_t reserved=1u<<20;
	std::uint64_t usb=1;
	Fixture(){ CHECK(bindings.set(0,3,11) && bindings.set(0,4,22)); }
	SplitReleaseState remoteState() const{ if(!remote){ return SplitReleaseState::Unavailable; } if(waiting){ return SplitReleaseState::Waiting; } return SplitReleaseState::Released; }
	bool step(std::uint32_t raw){
		master.now+=5; master.raw=raw; scan.beforeScan(master,service,bindings,session,master.now,reserved,eligible && remote);
		master.scan(); return scan.afterScan(master,service,bindings,session,[&](){ return master.now; },[&](){ return usb; },[&](){ return eligible; },[&](){ return remoteState(); });
	}
	void steps(std::uint32_t raw,unsigned n=2){ for(unsigned i=0;i<n;++i){ CHECK(!step(raw)); } }
	bool normal(){ return scan.allowNormalReport(master,service,bindings,session,[&](){ return master.now; },[&](){ return usb; },[&](){ return eligible; },[&](){ return remoteState(); }); }
};
void testCapture(){
	Fixture f; const auto key=1u<<3;
	f.steps(0,3); f.steps(key); f.steps(0); CHECK(f.step(0) && f.service.selected==11 && f.service.queued==1 && f.master.forwarded.empty());
	CHECK(!f.normal()); f.remote=false; CHECK(!f.normal() && f.service.drain); f.session.held=false; CHECK(f.normal());
	f.remote=true; f.steps(0,3); f.steps(key); f.steps(key|(1u<<4)); f.steps(key); f.steps(0,4); CHECK(f.service.queued==1);
	f.steps(key); f.steps(0,1); f.steps(1u<<4,1); f.steps(0,4); CHECK(f.service.queued==1);
	f.steps(key); f.master.capture.request(key); f.steps(key); f.master.capture.request(0); f.steps(0,4); CHECK(f.service.queued==1 && f.master.forwarded.empty());
	f.steps(key); f.eligible=false; f.steps(key); f.eligible=true; f.steps(0,4); CHECK(f.service.queued==1 && f.master.forwarded.empty());
	f.steps(key); ++f.usb; f.steps(0,4); CHECK(f.service.queued==1);
	f.steps(key); CHECK(f.bindings.set(0,3,33)); f.steps(0,4); CHECK(f.service.queued==1);
	f.steps(key); f.steps(0); CHECK(f.step(0) && f.service.selected==33 && f.service.queued==2);
}
void testArbitration(){
	Fixture f; const auto key=1u<<3;
	f.master.capture.request(key); f.steps(0,3); f.steps(key); CHECK(!f.master.capture.oathMask() && f.master.forwarded.empty());
	f.master.capture.request(0); f.steps(key); f.steps(0,4); CHECK(f.service.queued==0 && f.master.forwarded.empty());
	f.service.available=false; f.steps(key); CHECK(f.master.forwarded.size()==1 && f.master.forwarded.back().down); f.service.available=true;
	f.steps(0,4); CHECK(f.master.forwarded.size()==2 && !f.master.forwarded.back().down && f.service.queued==0);
	CHECK(oathCaptureMask(f.bindings,0,0)==((1u<<3)|(1u<<4))); CHECK(!oathCaptureMask(f.bindings,0,key));
	CHECK(f.bindings.set(0,18,55)); CHECK(!oathCaptureMask(f.bindings,0,0)); CHECK(f.bindings.set(0,18,0));
	CHECK(f.bindings.set(0,KeysPerSide,55)); CHECK(!oathCaptureMask(f.bindings,0,0)); CHECK(!oathCaptureMask(f.bindings,Layers,0));
}
void testWaiting(){
	Fixture f; const auto key=1u<<3;
	f.steps(0,3); f.waiting=true; f.steps(key); f.steps(0,4);
	CHECK(!f.service.queued && !f.session.blocked() && f.master.forwarded.empty());
	f.waiting=false; CHECK(f.step(0) && f.service.queued==1 && f.session.blocked());
	f.waiting=true; CHECK(!f.normal() && !f.service.drain && !f.service.pressReady);
	f.waiting=false; CHECK(!f.normal() && f.service.pressReady); f.session.held=false;
	f.steps(0,3); f.steps(key); f.waiting=true; f.steps(0,4); f.steps(key); f.waiting=false; f.steps(0,4); CHECK(f.service.queued==1);
	f.steps(key); f.waiting=true; f.steps(0,4); f.remote=false; f.steps(0); f.remote=true; f.waiting=false; f.steps(0,4); CHECK(f.service.queued==1);
	f.steps(key); f.steps(0); CHECK(f.step(0) && f.service.queued==2);
}
int main(){ testCapture(); testArbitration(); testWaiting(); std::cout<<"SS44 OATH scan PASS\n"; }
