#include "runtime.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
namespace {
unsigned edges=0;
void edge(){ ++edges; }
}
void testEntropyInput(){
	std::array<Action,KeyCount*Layers> map{}; map[0]=key(4); map[KeysPerSide]=key(5);
	Master master(map,300,24,60);
	bool raw[Rows][Cols]{}; std::size_t row=0;
	auto scan=[&](std::uint32_t now){ master.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return raw[row][c]; },[](std::size_t){}); master.tick(now); };
	auto quiet=[&](){ CHECK(master.report()==Report{} && !master.reports().front()); };
	CHECK(!master.beginEntropyInput(0,true,edge)); scan(0); scan(5);
	CHECK(!master.beginEntropyInput(5,false,edge)); CHECK(master.beginEntropyInput(5,true,edge));
	raw[0][0]=true; scan(6); scan(11); CHECK(edges==1); quiet();
	master.remote(Event{KeysPerSide,true,12}); master.remote(Event{KeysPerSide,false,13}); CHECK(edges==1); quiet();
	CHECK(!master.finishEntropyInput(13,true)); raw[0][0]=false; scan(14); scan(19); scan(24); CHECK(edges==2); quiet();
	CHECK(!master.finishEntropyInput(24,false)); CHECK(!master.finishEntropyInput(30,true)); scan(29); scan(34); CHECK(master.finishEntropyInput(34,true)); CHECK(!master.entropyBlocked());
	raw[0][0]=true; scan(35); scan(40); CHECK(master.report().keys[0]==4 && edges==2);
	master.remote(Event{KeysPerSide,true,41}); CHECK(master.report().keys[1]==5 && edges==2);
}
int main(){ testEntropyInput(); std::cout<<"SS44 entropy input isolation PASS\n"; }
