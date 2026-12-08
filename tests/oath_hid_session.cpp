#include "hid_session.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Coordinator {
	bool writing=false,deny=false,failFinish=false; std::uint64_t read=0,serial=0;
	bool writeActive() const{ return writing; }
	std::uint64_t beginRead(std::uint32_t){ if(writing || deny || read){ return 0; } read=++serial; return read; }
	bool finishRead(std::uint64_t id){ CHECK(id==read && id); if(failFinish){ return false; } read=0; return true; }
};
struct Port {
	bool held=false,delivered=false; unsigned sends=0; std::uint64_t ticket=0;
	bool blocked() const{ return held; }
	bool acquire(std::uint64_t s){ if(held || s!=1){ return false; } held=true; return true; }
	bool live(std::uint64_t s){ return s==1 && held; }
	std::uint64_t submit(std::uint64_t s,std::uint8_t){ CHECK(live(s)); ++sends; delivered=false; return ++ticket; }
	OathHidCompletion completion(std::uint64_t s,std::uint64_t t){ CHECK(live(s) && t==ticket); return delivered?OathHidCompletion::Delivered:OathHidCompletion::Pending; }
	void finish(std::uint64_t,bool){ held=false; }
	void pollDrain(){}
};
int main(){
	Coordinator coordinator; Port port; OathHidSession<Port,Coordinator> session(port,coordinator); OathHidScope scope{OathHidOrigin::Manager,7,1,2,3,0,4,5,6};
	const std::uint8_t digits[]={'0','1','2','3','4','5'}; bool permitted=true; std::uint64_t now=0;
	const auto live=[&](const OathHidScope&){ return permitted; }; const auto current=[](std::uint16_t,std::uint64_t){ return true; };
	const auto start=[&](){ return session.start(scope,++now,digits,6,0,0,live,current); };
	const auto seal=[&](){ return session.seal(static_cast<std::uint32_t>(now)); }; const auto tick=[&](){ return session.tick(++now,live,current); };
	CHECK(!start() && !seal()); coordinator.writing=true; CHECK(start()); CHECK(tick()==OathHidResult::Aborted && !port.sends);
	CHECK(start() && !seal() && !session.blocked()); CHECK(start()); coordinator.writing=false; coordinator.deny=true; CHECK(!seal() && !session.blocked()); coordinator.deny=false;
	coordinator.writing=true; CHECK(start()); coordinator.writing=false; CHECK(seal() && coordinator.read && !seal()); CHECK(tick()==OathHidResult::Pending && port.sends==1 && coordinator.read);
	for(unsigned i=0;i<12;++i){ port.delivered=true; tick(); } CHECK(!coordinator.read && !session.blocked());
	coordinator.writing=true; CHECK(start()); coordinator.writing=false; CHECK(seal()); tick(); permitted=false; CHECK(tick()==OathHidResult::Aborted && !coordinator.read); permitted=true;
	coordinator.writing=true; CHECK(start()); coordinator.writing=false; CHECK(seal()); session.cancel(); CHECK(!coordinator.read && !session.blocked());
	coordinator.writing=true; CHECK(start()); coordinator.writing=false; CHECK(seal()); coordinator.failFinish=true; session.cancel(); CHECK(session.blocked()); coordinator.writing=true; CHECK(!start());
	std::cout<<"OATH HID session PASS\n";
}
