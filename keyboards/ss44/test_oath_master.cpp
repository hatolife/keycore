#include "runtime.hpp"
#include "oath_scan.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Session { bool held=false; bool blocked() const{ return held; } };
struct Service {
	OathPhysicalTrigger trigger;
	std::uint64_t now=0,selected=0;
	bool available=true,draining=false;
	bool physicalHidAvailable(){ return available; }
	void cancelPhysicalInput(){ trigger.cancel(); }
	template<class B,class S,class U,class L,class E,class R> bool samplePhysicalHid(const B& b,std::uint64_t pressed,S& s,U usb,L layer,E eligible,R ready){
		const auto result=trigger.sample(b,{usb(),1,b.generation(),layer(),1,1},pressed,now,eligible(),ready());
		if(!result.id){ return false; } selected=result.id; s.held=true; return true;
	}
	template<class S,class U,class B,class L,class E,class R> void tickHid(S& s,U,const B&,L,E eligible,R){ if(s.held && !eligible()){ draining=true; } }
};
struct Fixture {
	std::array<Action,KeyCount*Layers> map{};
	Master master{map,100,10,30};
	OathKeyBindings<2> bindings;
	OathScan scan;
	Service service;
	Session session;
	std::uint32_t now=0,raw=0;
	std::size_t row=0;
	bool remote=true;
	Fixture(){ map[3]=key(4); map[4]=key(5); map[KeysPerSide]=key(4); CHECK(bindings.set(0,3,11)); }
	void matrix(){ master.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return (raw&(1u<<(row*Cols+c)))!=0; },[](std::size_t){}); master.tick(now); }
	bool step(std::uint32_t bits){
		now+=5; raw=bits; service.now=now; scan.beforeScan(master,service,bindings,session,now,1u<<20,remote); matrix();
		LocalPhysicalSample sample;
		if(master.oathCaptureActive(1u<<3)){ CHECK(!master.takeLocalPhysical(now,sample)); }
		return scan.afterScan(master,service,bindings,session,[&](){ return now; },[](){ return std::uint64_t{1}; },[](){ return true; },[&](){ return remote; });
	}
	void steps(std::uint32_t bits,unsigned n=2){ for(unsigned i=0;i<n;++i){ CHECK(!step(bits)); } }
	bool normal(){ return scan.allowNormalReport(master,service,bindings,session,[&](){ return now; },[](){ return std::uint64_t{1}; },[](){ return true; },[&](){ return remote; }); }
	void drain(){ while(master.reports().front()){ master.reports().pop(); } }
};
void testMaster(){
	Fixture f; const auto bit=1u<<3;
	f.steps(0,3); f.steps(bit); CHECK(f.master.report()==Report{} && !f.master.reports().front());
	f.steps(0); CHECK(f.step(0) && f.service.selected==11 && !f.normal());
	// 配送中の通常入力は送信待ちのまま保持し、OTPを中止する。
	f.steps(1u<<4); CHECK(f.master.report().keys[0]==5 && !f.normal() && f.service.draining && f.master.reports().front());
	f.session.held=false; CHECK(f.normal()); f.steps(0,3); f.drain(); f.service.selected=0;
	// 左側のOTPと同じHID usageを出す右側入力も承認に使用しない。
	f.master.remote({KeysPerSide,true,f.now}); f.remote=false; f.steps(0); CHECK(f.master.report().keys[0]==4 && !f.service.selected);
	f.master.remote({KeysPerSide,false,f.now}); f.remote=true; f.drain(); f.steps(0,3);
	// OTPの押下を既存承認へ切り替えても、旧押下と解放は再利用しない。
	f.steps(bit); f.master.requestLocalCapture(bit); f.steps(bit); CHECK(!f.master.oathCaptureActive(bit));
	LocalPhysicalSample sample; CHECK(!f.master.takeOathPhysical(f.now,sample)); CHECK(!f.master.takeLocalPhysical(f.now,sample));
	f.steps(0,3); CHECK(f.master.takeLocalPhysical(f.now,sample) && !sample.raw && !sample.stable);
	f.master.requestLocalCapture(0); f.steps(0,3); CHECK(!f.service.selected && f.master.report()==Report{} && !f.master.reports().front());
	// 解除状態がない場合の通常キー押下・解放を維持する。
	f.service.available=false; f.steps(bit); CHECK(f.master.report().keys[0]==4); f.service.available=true;
	f.steps(0,3); CHECK(f.master.report()==Report{} && !f.service.selected); f.drain();
	f.steps(0,3); f.steps(bit); f.steps(0); CHECK(f.step(0) && f.service.selected==11);
}
#ifdef SS44_FIDO_LOCAL_PRESENCE
void testFidoPriority(){
	Fixture f; const auto bit=1u<<3;
	f.steps(0,3); CHECK(f.master.oathCaptureActive(bit));
	f.master.beginConditionalPresence(bit); CHECK(!f.master.oathCaptureActive(bit) && !f.master.requestOathCapture(bit));
	f.master.phaseConditionalPresence(true,false); f.steps(bit); CHECK(f.master.conditionalPresenceSeen()==bit && !f.service.selected && !f.master.reports().front());
	f.master.phaseConditionalPresence(true,true); f.steps(0,3); CHECK(!f.master.requestOathCapture(bit) && !f.service.selected);
	f.master.endConditionalPresence(true,false); f.steps(0,3); f.steps(bit); f.steps(0); CHECK(f.step(0) && f.service.selected==11);
}
#endif
int main(){
	testMaster();
#ifdef SS44_FIDO_LOCAL_PRESENCE
	testFidoPriority();
#endif
	std::cout<<"SS44 OATH Master PASS\n";
}
