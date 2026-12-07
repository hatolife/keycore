#include "runtime.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testSplit(){
	std::array<Action,KeyCount*Layers> map{};
	for(unsigned i=0;i<KeysPerSide;++i){ map[i]=key(static_cast<std::uint8_t>(4+i)); map[KeysPerSide+i]=key(static_cast<std::uint8_t>(4+KeysPerSide+i)); }
	Master master(map,175,10,30); bool raw[Rows][Cols]{}; std::size_t row=0;
	auto scan=[&](std::uint32_t now){ master.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return raw[row][c]; },[](std::size_t){}); };
	for(unsigned i=0;i<4;++i){ raw[0][i]=true; } scan(0); scan(5);
	for(unsigned i=0;i<4;++i){ master.remote({KeysPerSide+i,true,6+i}); }
	const auto snapshot=master.nkroSnapshot();
	for(unsigned i=0;i<4;++i){ CHECK(snapshot[1+(4+i)/8]&(1u<<((4+i)%8))); const auto u=4+KeysPerSide+i; CHECK(snapshot[1+u/8]&(1u<<(u%8))); }
	auto& q=master.reports(); KeyboardWireReport wire;
	CHECK(q.select(KeyboardProtocol::Boot) && q.next(wire) && wire.size==8 && wire.bytes[2]==1); q.pop();
	CHECK(q.select(KeyboardProtocol::Report) && q.next(wire) && wire.size==29 && wire.bytes==snapshot); q.pop();
	for(unsigned i=0;i<4;++i){ master.remote({KeysPerSide+i,false,10+i,true}); raw[0][i]=false; } scan(14); scan(19);
	q.resync(); CHECK(q.next(wire) && wire.bytes==NkroReport{}); q.pop(); CHECK(master.report()==Report{});
}
int main(){ testSplit(); std::cout<<"SS44 NKRO host PASS\n"; }
