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
void testDynamicDance(){
	std::array<Action,KeyCount*Layers> map{}; map[KeysPerSide]=key(4); map[KeysPerSide+1]=momentary(1); map[KeyCount+KeysPerSide]=key(5);
	DynamicKeymap dynamic(map.data(),KeyCount,Layers); Master master(map,175,10,60);
	DanceEntry entries[]{{KeysPerSide,0,{{key(20),key(21),{}},key(22),2}},{KeysPerSide,1,{{key(23),{},{}},key(24),1}}};
	entries[0].binding.term=50;
	std::array<std::uint8_t,80> image{}; CHECK(saveDanceImage(dynamic,BoardId,entries,2,image.data(),image.size()));
	auto scan=[&](std::uint32_t t){ master.scan(t,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); };
	auto apply=[&](std::uint32_t t,bool allowed,bool released){ return master.applyDanceImage(dynamic,image.data(),image.size(),t,allowed,released); };
	auto drain=[&](){ while(master.reports().front()){ master.reports().pop(); } };
	CHECK(!apply(0,true,true)); scan(0); scan(5); CHECK(!apply(5,false,true) && !apply(5,true,false) && apply(5,true,true));
	master.remote({KeysPerSide,true,6}); master.remote({KeysPerSide,false,7}); scan(10); CHECK(!apply(10,true,true));
	master.remote({KeysPerSide,true,11}); master.remote({KeysPerSide,false,12}); CHECK(master.reports().front() && master.reports().front()->keys[0]==21); scan(15); CHECK(!apply(15,true,true)); drain(); CHECK(apply(15,true,true));
	master.remote({KeysPerSide+1,true,16}); master.remote({KeysPerSide,true,17}); master.remote({KeysPerSide,false,18}); CHECK(master.reports().front() && master.reports().front()->keys[0]==23); drain(); master.remote({KeysPerSide+1,false,19});
	master.remote({KeysPerSide,true,20}); master.remote({KeysPerSide,false,21}); master.remote({KeysPerSide,false,22,true}); master.tick(100); CHECK(!master.reports().front());
	std::array<std::uint8_t,16> empty{}; CHECK(saveDanceImage(dynamic,BoardId,nullptr,0,empty.data(),empty.size())); scan(100); scan(105); CHECK(master.applyDanceImage(dynamic,empty.data(),empty.size(),105,true,true));
	master.remote({KeysPerSide,true,106}); CHECK(master.report().keys[0]==4); master.remote({KeysPerSide,false,107}); CHECK(master.report()==Report{});
}
int main(){ testDance(); testDynamicDance(); std::cout<<"SS44 Tap Dance PASS\n"; }
