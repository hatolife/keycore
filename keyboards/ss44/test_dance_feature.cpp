#include "runtime.hpp"
#include <dance_feature.hpp>
#include <dance_save_target.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testFeature(){
	std::array<Action,KeyCount*Layers> actions{}; DynamicKeymap map(actions.data(),KeyCount,Layers); Master master(actions,175,10,60);
	Configuration config(map,BoardId); KeymapTransaction<KeyCount*Layers> normal(map,BoardId,100); DanceFeature<KeyCount*Layers,DanceCapacity,Master> feature(config,normal,map,master,BoardId,100);
	DanceEntry entry{KeysPerSide,0,{{key(20),{},{}},key(21),1}}; std::array<std::uint8_t,48> image{}; CHECK(saveDanceImage(map,BoardId,&entry,1,image.data(),image.size()));
	auto scan=[&](std::uint32_t now){ master.scan(now,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); };
	std::uint8_t seq=0; std::uint32_t now=5; bool allowed=true,remote=true;
	auto request=[&](std::uint8_t op){ ConfigPacket p{}; p[0]=1; p[1]=op; p[2]=++seq; return p; };
	auto exchange=[&](ConfigPacket p){ ConfigPacket r{}; CHECK(feature.set(p.data(),p.size(),1,now,allowed,master.inputsReleased(now,remote))); CHECK(feature.get(r.data(),r.size())==r.size() && r[2]==p[2]); return r; };
	auto begin=request(13); imageWrite32(begin.data()+4,BoardId); imageWrite32(begin.data()+8,static_cast<std::uint32_t>(image.size()));
	scan(0); scan(5); allowed=false; CHECK(exchange(begin)[3]==4); allowed=true; remote=false; CHECK(exchange(begin)[3]==5); remote=true;
	CHECK(exchange(begin)[3]==0); for(std::size_t i=0;i<image.size();i+=8){ auto p=request(14); imageWrite32(p.data()+4,static_cast<std::uint32_t>(i)); std::copy_n(image.data()+i,8,p.data()+8); CHECK(exchange(p)[3]==0); }
	CHECK(exchange(request(15))[3]==0 && master.danceCount()==1);
	DanceSaveTarget<DanceCapacity> target(BoardId); CHECK(target.capture(map,master) && target.matches(map,master));
	CHECK(master.matchesDanceImage(map,image.data(),image.size()));
	entry.binding.taps[0]=key(22); std::array<std::uint8_t,48> changed{}; CHECK(saveDanceImage(map,BoardId,&entry,1,changed.data(),changed.size()));
	CHECK(master.applyDanceImage(map,changed.data(),changed.size(),now,true,true) && !target.matches(map,master));
	CHECK(master.applyDanceImage(map,image.data(),image.size(),now,true,true) && target.matches(map,master));
	auto info=exchange(request(11)); CHECK(info[3]==0 && imageRead32(info.data()+4)==image.size() && imageRead32(info.data()+8)==DanceCapacity);
	for(std::size_t i=0;i<image.size();i+=8){ auto p=request(12); imageWrite32(p.data()+4,static_cast<std::uint32_t>(i)); auto r=exchange(p); CHECK(r[3]==0 && std::equal(r.begin()+8,r.end(),image.begin()+i)); }
	master.remote({KeysPerSide,true,6}); master.remote({KeysPerSide,false,7}); CHECK(master.reports().front() && master.reports().front()->keys[0]==20);
}
int main(){ testFeature(); std::cout<<"SS44 Dance Feature PASS\n"; }
