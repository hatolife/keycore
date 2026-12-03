#include "runtime.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testInputStop(){
	std::array<Action,KeyCount*Layers> map{};
	map[0]=layerTap(4,1); map[1]=key(5); map[22]=momentary(1);
	Master master(map,300,24,60);
	bool raw[Rows][Cols]{}; std::size_t row=0;
	auto scan=[&](std::uint32_t now){ master.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return raw[row][c]; },[](std::size_t){}); };
	auto drain=[&](){ while(master.reports().front()){ master.reports().pop(); } };
	CHECK(!master.inputsReleased(0,true)); scan(0); CHECK(!master.inputsReleased(0,true)); scan(5); CHECK(master.inputsReleased(5,true));
	CHECK(!master.inputsReleased(5,false) && !master.inputsReleased(11,true)); scan(11); CHECK(!master.inputsReleased(11,true)); scan(16); CHECK(master.inputsReleased(16,true));
	raw[0][2]=true; scan(17); CHECK(master.report()==Report{} && !master.inputsReleased(17,true));
	scan(22); CHECK(!master.inputsReleased(22,true)); raw[0][2]=false; scan(23); scan(28); CHECK(!master.inputsReleased(28,true)); scan(33); CHECK(master.inputsReleased(33,true));
	raw[0][0]=true; scan(34); scan(39); CHECK(master.report()==Report{} && !master.inputsReleased(39,true)); raw[0][0]=false; scan(40); scan(45); scan(50); CHECK(!master.inputsReleased(50,true)); drain(); CHECK(master.inputsReleased(50,true));
	master.remote(Event{22,true,50}); CHECK(master.report()==Report{} && !master.inputsReleased(50,true)); master.remote(Event{22,false,51,true}); CHECK(!master.inputsReleased(51,false)); CHECK(master.inputsReleased(51,true));
	master.reports().resync(); CHECK(!master.inputsReleased(51,true)); drain(); CHECK(master.inputsReleased(51,true));
	raw[3][5]=true; scan(52); CHECK(master.inputsReleased(52,true));
	Master wrap(map,300,24,60); auto empty=[&](std::uint32_t t){ wrap.scan(t,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); }; empty(0xfffffffdu); empty(2); CHECK(wrap.inputsReleased(2,true)); CHECK(!wrap.inputsReleased(8,true));
}
int main(){ testInputStop(); std::cout<<"SS44 input stop PASS\n"; }
