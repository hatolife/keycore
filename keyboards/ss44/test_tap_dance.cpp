#include "runtime.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testDance(){
	std::array<Action,KeyCount*Layers> map{};
	std::array<DanceBinding,KeyCount> bindings{};
	bindings[KeysPerSide].taps={{key(4),key(5),{}}};
	bindings[KeysPerSide].hold=key(6); bindings[KeysPerSide].count=2;
	Master master(map,175,10,60,bindings.data(),100);
	auto frame=[&](std::uint32_t now,bool down){ Frame req,resp; CHECK(master.poll(now,req)); resp.kind=SplitKind::State; resp.sequence=req.sequence; resp.keys[0]=down; CHECK(master.receive(resp,now)); };
	frame(0,true); frame(10,false); CHECK(!master.reports().front());
	master.tick(70); master.tick(200); CHECK(!master.reports().front());
	frame(210,true); frame(220,false); frame(230,true); frame(240,false);
	CHECK(master.reports().front() && master.reports().front()->keys[0]==5); master.reports().pop(); CHECK(master.reports().front() && *master.reports().front()==Report{}); master.reports().pop();
	frame(250,true); frame(290,true); frame(330,true); master.tick(350); CHECK(master.report().keys[0]==6);
	master.tick(390); CHECK(master.report()==Report{});
}
int main(){ testDance(); std::cout<<"SS44 Tap Dance PASS\n"; }
