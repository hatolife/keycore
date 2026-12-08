#include "record_hid_output.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Store {
	std::array<std::uint8_t,OathRecordBytes> image{}; unsigned writes=0,reads=0; bool save=true;
	void set(OathKind kind){ image={}; image[0]='K'; image[1]='C'; image[2]='O'; image[3]='A'; image[4]=1; image[5]=static_cast<std::uint8_t>(kind); image[7]=6; if(kind==OathKind::Totp){ image[8]=30; } image[10]=20; image[14]=1; image[288]='a'; image[544]=1; }
	template<class Fn> bool withRecord(std::uint64_t id,Fn fn){ ++reads; return id==7 && fn(image.data(),image.size(),writes+1); }
	bool advance(std::uint64_t id,std::uint64_t gen,std::uint64_t old,std::uint64_t next){ CHECK(id==7 && gen==writes+1 && next==old+1); if(!save){ return false; } CHECK(advanceOathRecordCounter(image.data(),image.size(),old)); ++writes; return true; }
};
struct Port {
	bool held=false,allow=true,delivered=false; unsigned sends=0; std::uint64_t ticket=0;
	bool blocked() const{ return held; }
	bool acquire(std::uint64_t s){ if(!allow || held || s!=1){ return false; } held=true; return true; }
	bool live(std::uint64_t s){ return s==1 && held; }
	std::uint64_t submit(std::uint64_t s,std::uint8_t){ CHECK(live(s)); ++sends; delivered=false; return ++ticket; }
	OathHidCompletion completion(std::uint64_t s,std::uint64_t t){ CHECK(live(s) && t==ticket); return delivered?OathHidCompletion::Delivered:OathHidCompletion::Pending; }
	void finish(std::uint64_t,bool){ held=false; }
	void pollDrain(){}
};
int main(){
	Store store; store.set(OathKind::Hotp); Port port; OathHidDelivery<Port> delivery(port); OathRecordOutput output; OathClock time; std::uint64_t ms=0;
	OathHidScope scope{OathHidOrigin::Physical,7,1,3,4,5,0,6,0}; bool permitted=true,physical=true,fresh=true,owner=true; unsigned calls=0;
	const auto now=[&](){ return ms; }; const auto live=[&](const OathHidScope& s){ return permitted && s.id==7 && s.lease==scope.lease; };
	const auto grant=[&](std::uint64_t id,OathOutput,OathEvidence& e){ CHECK(id==7); ++calls; e={true,owner,fresh,physical,false}; return true; };
	const auto calc=[](std::uint8_t,const std::uint8_t*,std::size_t,std::uint64_t n,unsigned,std::uint32_t& c){ c=static_cast<std::uint32_t>(n); return true; };
	const auto current=[&](std::uint16_t p,std::uint64_t n){ std::uint64_t actual=0; return time.readCounter(ms,p,actual) && n==actual; };
	const auto queue=[&](){ return queueOathHid(output,time,store,delivery,scope,{},now,grant,live,calc); };
	std::uint32_t code=99; unsigned digits=0;
	CHECK(output.get(store,time,7,OathOutput::Display,{},ms,grant,[](auto,auto){ return true; },calc,code,digits) && store.writes==1);
	ms=4999; CHECK(!queue() && store.writes==1 && !port.sends);
	ms=5000; physical=false; CHECK(!queue() && store.writes==1); physical=true; store.save=false; CHECK(!queue() && store.writes==1 && !port.held);
	ms=10000; store.save=true; port.allow=false; CHECK(!queue() && store.writes==2 && !port.sends); port.allow=true;
	ms=15000; CHECK(queue() && store.writes==3 && port.sends==0); CHECK(!queue()); delivery.tick(++ms,live,current); CHECK(port.sends==1); permitted=false; CHECK(delivery.tick(++ms,live,current)==OathHidResult::Aborted && store.writes==3); permitted=true;
	scope.origin=OathHidOrigin::Manager; scope.binding=0; scope.channel=9; scope.owner=10; ms=20000; fresh=false; CHECK(!queue() && store.writes==3); fresh=true; owner=false; CHECK(!queue() && store.writes==3); owner=true;
	CHECK(queue() && store.writes==4); delivery.cancel();
	ms=25000; store.set(OathKind::Totp); CHECK(!queue() && !port.held); ms=30000; CHECK(time.synchronize(ms,89900,1,true,true)); CHECK(queue() && store.writes==4); ms+=200; CHECK(delivery.tick(ms,live,current)==OathHidResult::Aborted && port.sends==1);
	CHECK(calls>0); std::cout<<"OATH shared gate HID PASS\n";
}
