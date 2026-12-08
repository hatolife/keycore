#include "hid_delivery.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Port {
	bool held=false,draining=false,delivered=false; unsigned sends=0; std::uint64_t ticket=0;
	bool blocked() const{ return held || draining; }
	bool acquire(std::uint64_t s){ if(blocked() || s!=1){ return false; } held=true; return true; }
	bool live(std::uint64_t s){ return s==1 && held; }
	std::uint64_t submit(std::uint64_t s,std::uint8_t){ CHECK(live(s)); delivered=false; ++sends; return ++ticket; }
	OathHidCompletion completion(std::uint64_t s,std::uint64_t t){ CHECK(live(s) && t==ticket); return delivered?OathHidCompletion::Delivered:OathHidCompletion::Pending; }
	void finish(std::uint64_t,bool ok){ held=false; draining=!ok; }
	void pollDrain(){ if(delivered){ draining=false; } }
};
int main(){
	Port port; OathHidDelivery<Port> delivery(port); OathHidScope scope{OathHidOrigin::Physical,2,1,3,4,5,0,6,0};
	const std::uint8_t digits[]={'0','0','1','2','3','4'}; bool permitted=true; std::uint64_t counter=7;
	const auto live=[&](const OathHidScope& s){ return permitted && s.id==scope.id && s.usb==scope.usb && s.lease==scope.lease && s.fido==scope.fido && s.binding==scope.binding && s.generation==scope.generation && s.origin==scope.origin && s.owner==scope.owner && s.channel==scope.channel; };
	const auto current=[&](std::uint16_t p,std::uint64_t c){ return p==30 && c==counter; };
	CHECK(!delivery.start({},0,digits,6,30,7,live,current)); CHECK(!delivery.start(scope,0,digits,6,30,6,live,current)); CHECK(!delivery.start(scope,0,digits,6,1,7,live,current));
	CHECK(delivery.start(scope,0,digits,6,30,7,live,current) && port.sends==0); CHECK(!delivery.start(scope,0,digits,6,30,7,live,current));
	CHECK(delivery.tick(1,live,current)==OathHidResult::Pending && port.sends==1); ++counter; CHECK(delivery.tick(2,live,current)==OathHidResult::Aborted && port.sends==1 && delivery.blocked());
	CHECK(!delivery.start(scope,3,digits,6,30,counter,live,current)); port.delivered=true; delivery.tick(3,live,current); CHECK(!delivery.blocked());
	CHECK(delivery.start(scope,10,digits,6,0,99,live,current)); delivery.tick(11,live,current); ++scope.lease; CHECK(delivery.tick(12,live,current)==OathHidResult::Aborted); port.delivered=true; delivery.tick(13,live,current);
	scope.origin=OathHidOrigin::Manager; scope.binding=0; scope.channel=8; scope.owner=9; CHECK(delivery.start(scope,20,digits,6,0,99,live,current)); delivery.tick(21,live,current); ++scope.owner; CHECK(delivery.tick(22,live,current)==OathHidResult::Aborted); port.delivered=true; delivery.tick(23,live,current);
	CHECK(delivery.start(scope,30,digits,6,30,counter,live,current)); delivery.tick(31,live,current); for(unsigned i=0;i<12;++i){ port.delivered=true; delivery.tick(32+i,live,current); } CHECK(delivery.result()==OathHidResult::Sent && !delivery.blocked());
	CHECK(delivery.start(scope,50,digits,6,0,99,live,current)); permitted=false; CHECK(delivery.tick(51,live,current)==OathHidResult::Aborted);
	std::cout<<"OATH HID delivery PASS\n";
}
