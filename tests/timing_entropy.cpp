#include <timing_entropy.hpp>
#include <array>
#include <algorithm>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testTiming(){
	TimingEntropy t; std::array<std::uint8_t,32> out{}; unsigned calls=0;
	auto sink=[&](const std::uint8_t* bytes,std::size_t n){ CHECK(n==out.size()); std::copy_n(bytes,n,out.begin()); ++calls; return true; };
	CHECK(!t.physicalEdge(0) && !t.finish(sink)); CHECK(t.start() && t.physicalEdge(100)); CHECK(!t.finish(sink) && calls==0);
	CHECK(t.start() && t.physicalEdge(100) && t.physicalEdge(119)); CHECK(!t.physicalEdge(119) && t.intervals()==1); CHECK(t.physicalEdge(242) && t.intervals()==2); CHECK(t.finish(sink) && !t.active() && t.intervals()==0 && calls==1);
	const std::array<std::uint8_t,32> expected{{0x18,0x54,0x69,0xac,0x0e,0x0a,0x2d,0x04,0x02,0x70,0x95,0xf5,0x18,0x2f,0x2e,0x7f,0x91,0x75,0x42,0x79,0x9c,0x2b,0xc7,0x96,0x2b,0xef,0xc1,0x5b,0xc0,0x3a,0x1c,0x75}}; CHECK(out==expected);
	CHECK(t.start() && t.physicalEdge(500) && t.physicalEdge(519) && t.physicalEdge(642) && t.finish(sink)); CHECK(out==expected);
	CHECK(t.start() && t.physicalEdge(500) && t.physicalEdge(520) && t.physicalEdge(643) && t.finish(sink)); CHECK(out!=expected);
	CHECK(t.start() && t.physicalEdge(100) && !t.physicalEdge(99)); CHECK(!t.active() && !t.finish(sink));
	CHECK(t.start() && t.physicalEdge(100) && t.physicalEdge(200)); t.cancel(); CHECK(!t.finish(sink));
	CHECK(t.start() && t.physicalEdge(1) && t.physicalEdge(2)); CHECK(!t.finish([](const std::uint8_t*,std::size_t){ return false; }) && !t.active());
	CHECK(calls==3);
}
int main(){ testTiming(); std::cout<<"timing entropy tests PASS\n"; }
