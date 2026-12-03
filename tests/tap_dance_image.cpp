#include <tap_dance_image.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testImage(){
	Action actions[6]{}; DynamicKeymap map(actions,3,2);
	DanceEntry entries[2]{{0,0,{{key(4),key(5),key(6)},key(0,2),3}},{0,1,{{key(7),key(8),{}},key(9),2}}};
	entries[0].binding.multiHolds={{key(10),key(11)}}; entries[0].binding.multiHoldMask=3; entries[0].binding.term=125;
	entries[1].binding.taps[2]=key(12); entries[1].binding.multiHolds[1]=key(13);
	std::array<std::uint8_t,80> image{}; CHECK(danceImageSize(map,2)==image.size());
	CHECK(saveDanceImage(map,7,entries,2,image.data(),image.size())); CHECK(image[4]==1 && image[16]==3 && image[17]==3 && image[18]==125);
	DanceEntry loaded[2]{}; std::size_t count=99;
	CHECK(loadDanceImage(map,7,image.data(),image.size(),loaded,2,count)); CHECK(count==2 && loaded[1].layer==1 && loaded[0].binding.term==125 && loaded[0].binding.multiHolds[1].usage==11 && loaded[1].binding.taps[2].usage==0 && loaded[1].binding.multiHolds[1].usage==0);
	std::array<std::uint8_t,80> round{}; CHECK(saveDanceImage(map,7,loaded,count,round.data(),round.size()) && round==image);
	loaded[0].key=2; count=99;
	auto invalid=[&](std::size_t offset,std::uint8_t value){ auto bad=image; bad[offset]=value; imageWrite32(bad.data()+bad.size()-4,keymapCrc(bad.data(),bad.size()-4)); CHECK(!loadDanceImage(map,7,bad.data(),bad.size(),loaded,2,count)); CHECK(loaded[0].key==2 && count==99); };
	invalid(4,2); invalid(14,2); invalid(15,1); invalid(16,0); invalid(17,8); invalid(20,1); invalid(23,1); invalid(46,0); invalid(64,1); invalid(75,2);
	CHECK(!loadDanceImage(map,8,image.data(),image.size(),loaded,2,count)); CHECK(!loadDanceImage(map,7,image.data(),image.size(),loaded,1,count)); CHECK(!loadDanceImage(map,7,image.data(),image.size()-1,loaded,2,count));
	auto bad=image; bad[20]^=1; CHECK(!loadDanceImage(map,7,bad.data(),bad.size(),loaded,2,count)); CHECK(loaded[0].key==2 && count==99);
	entries[1].layer=0; CHECK(!saveDanceImage(map,7,entries,2,round.data(),round.size()) && round==image);
	std::array<std::uint8_t,16> empty{}; CHECK(saveDanceImage(map,7,nullptr,0,empty.data(),empty.size())); CHECK(loadDanceImage(map,7,empty.data(),empty.size(),nullptr,0,count) && count==0);
}
int main(){ testImage(); std::cout<<"tap dance image tests PASS\n"; }
