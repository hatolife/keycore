#include "capture_mode.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Collector {
	bool running=false; unsigned count=0, starts=0; bool fail=false;
	bool start(){ ++starts; count=0; running=true; return true; }
	void cancel(){ running=false; count=0; }
	bool active() const{ return running; }
	unsigned intervals() const{ return count; }
	bool physicalEdge(std::uint64_t){ if(fail){ cancel(); return false; } ++count; return true; }
	template<class Sink> bool finish(Sink sink){ unsigned char digest[32]{}; return sink(digest,32); }
};
using Mode=EntropyCaptureMode<Collector>;
void testCapture(){
	Collector c; Mode mode(c); unsigned mixed=0;
	auto sink=[&](const unsigned char*,std::size_t size){ CHECK(size==32); ++mixed; return true; };
	mode.localEdge(1); CHECK(c.count==0 && !mode.blocked());
	CHECK(!mode.begin(2,0,true,true) && !mode.begin(2,1,false,true) && !mode.begin(2,1,true,false) && c.starts==0);
	CHECK(mode.begin(10,1,true,true) && mode.blocked()); CHECK(!mode.begin(11,1,true,true));
	for(unsigned i=0;i<200;++i){ mode.localEdge(20+i); }
	CHECK(c.count==Mode::maxIntervals && mode.finish(300,1,true,sink) && mixed==1 && !c.active());
	CHECK(mode.blocked()); mode.poll(301,1,true,true); mode.poll(302,1,true,false); mode.poll(303,1,true,true); mode.poll(20302,1,true,true); CHECK(mode.blocked()); mode.poll(20303,1,true,true); CHECK(!mode.blocked());
	CHECK(mode.begin(30000,1,true,true)); mode.localEdge(30001); CHECK(!mode.finish(30002,1,true,sink) && mixed==1); mode.poll(30003,1,true,true); mode.poll(50003,1,true,true); CHECK(!mode.blocked());
	CHECK(mode.begin(60000,1,true,true)); mode.poll(60001,2,true,false); CHECK(mode.blocked() && !c.active()); mode.localEdge(60002); CHECK(c.count==0); mode.poll(60003,2,false,true); mode.poll(60004,2,true,true); mode.poll(80004,2,true,true); CHECK(!mode.blocked());
	CHECK(mode.begin(90000,2,true,true)); mode.poll(90000+Mode::timeoutUs,2,true,false); CHECK(mode.blocked() && !c.active()); mode.poll(90001+Mode::timeoutUs,2,true,true); mode.poll(110001+Mode::timeoutUs,2,true,true); CHECK(!mode.blocked());
	CHECK(mode.begin(40000000,2,true,true)); c.fail=true; mode.localEdge(40000001); CHECK(mode.blocked() && !c.active()); mode.poll(40000002,2,true,true); mode.poll(40020002,2,true,true); CHECK(!mode.blocked());
	c.fail=false; CHECK(mode.begin(41000000,2,true,true)); mode.poll(40999999,2,true,true); CHECK(mode.blocked() && !c.active());
}
int main(){ testCapture(); std::cout<<"entropy capture tests PASS\n"; }
