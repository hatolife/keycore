#include "history_runtime.hpp"
#include "default_keymap.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Fixture {
	Keymap actions=defaultKeymap(); DynamicKeymap map{actions.data(),KeyCount,Layers}; Master master{actions,175,10,60}; HistoryRuntime runtime{master,map};
	HistoryRuntime::Legacy scratch{};
	void scan(std::uint32_t now){ master.scan(now,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); }
	void configure(unsigned count){
		CHECK(map.set(0,0,key(9))); scan(0); scan(5);
		std::array<DanceEntry,DanceCapacity> entries{}; std::array<std::uint8_t,HistoryRuntime::Codec::MaxDanceBytes> image{};
		for(unsigned i=0;i<count;++i){ auto id=i; if(count==1){ id=KeysPerSide; } entries[i]={static_cast<std::uint16_t>(id),0,{{key(20),{},{}},key(21),1}}; }
		const auto size=danceImageSize(map,count); CHECK(saveDanceImage(map,BoardId,entries.data(),count,image.data(),size) && master.applyDanceImage(map,image.data(),size,5,true,true));
	}
};
void testRoundTrip(){
	for(unsigned count: {0u,1u,32u}){
		Fixture src; src.configure(count); HistoryRuntime::Image image{}; CHECK(src.runtime.capture(src.scratch,image));
		Fixture dst; CHECK(dst.runtime.restoreAtBoot(image) && dst.master.danceCount()==count && dst.actions[0].usage==9);
		HistoryRuntime::Image read{}; CHECK(dst.runtime.capture(dst.scratch,read) && read==image);
		CHECK(!dst.runtime.restoreAtBoot(image));
		if(count){ dst.scan(0); dst.scan(5); dst.master.remote({KeysPerSide,true,6}); dst.master.remote({KeysPerSide,false,7}); CHECK(dst.master.reports().front() && dst.master.reports().front()->keys[0]==20); }
	}
}
void testReject(){
	Fixture src; src.configure(1); HistoryRuntime::Image image{}; CHECK(src.runtime.capture(src.scratch,image));
	for(auto offset: {std::size_t(0),std::size_t(16+12),std::size_t(16+896+12),image.size()-1}){ Fixture dst; auto bad=image; bad[offset]^=1; const auto before=dst.actions[0].usage; CHECK(!dst.runtime.restoreAtBoot(bad) && dst.actions[0].usage==before && !dst.master.danceCount()); CHECK(dst.runtime.restoreAtBoot(image)); }
	Fixture scanned; scanned.scan(0); const auto before=scanned.actions[0].usage; CHECK(!scanned.runtime.restoreAtBoot(image) && scanned.actions[0].usage==before && !scanned.master.danceCount());
	Fixture ticked; ticked.master.tick(0); CHECK(!ticked.runtime.restoreAtBoot(image));
	Fixture remote; remote.master.remote({KeysPerSide,true,1}); CHECK(!remote.runtime.restoreAtBoot(image));
	Keymap map=defaultKeymap(); DynamicKeymap dynamic(map.data(),KeyCount,Layers); std::array<DanceBinding,KeyCount> bindings{}; Master fixed(map,175,10,60,bindings.data()); HistoryRuntime runtime(fixed,dynamic);
	HistoryRuntime::Image invalid=image; CHECK(!runtime.capture(src.scratch,invalid) && invalid[0]==0 && !runtime.restoreAtBoot(image));
}
int main(){ testRoundTrip(); testReject(); std::cout<<"SS44 history runtime PASS\n"; }
