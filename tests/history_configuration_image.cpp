#include <history_configuration_image.hpp>
#include <history_capacity.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testConfigurationImage(){
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5);
	using Codec=HistoryConfigurationImage<896,32>; Codec codec(map);
	static_assert(Codec::ImageBytes==1952,"SS44 history image size");
	constexpr std::uint32_t board=7;
	Codec::Legacy old{}; CHECK(map.set(0,0,key(4)) && saveKeymap(map,board,old.data(),old.size()));
	Codec::Image image{}; CHECK(codec.fromLegacy(board,old,image));
	Codec::View v{}; CHECK(codec.view(board,image.data(),image.size(),v));
	CHECK(v.keymapSize==old.size() && v.danceSize==16 && std::equal(old.begin(),old.end(),v.keymap));
	std::size_t n=99; CHECK(loadDanceImage(map,board,v.dance,v.danceSize,nullptr,0,n) && n==0);
	const auto migrated=image;
	auto bad=old; bad[12]^=1; CHECK(!codec.fromLegacy(board,bad,image) && image==migrated);
	auto invalid=[&](std::size_t offset,std::uint8_t value){ auto altered=migrated; altered[offset]=value; CHECK(!codec.view(board,altered.data(),altered.size(),v) && !v.keymap && !v.dance); };
	invalid(0,0); invalid(4,2); invalid(5,1); invalid(8,0); invalid(12,0); invalid(13,255); invalid(16,0); invalid(16+896,0); invalid(image.size()-1,1);
	CHECK(!codec(0,image.data(),image.size()) && !codec(board+1,image.data(),image.size()) && !codec(board,image.data(),image.size()-1));
	std::array<DanceEntry,33> entries{};
	for(std::size_t i=0;i<entries.size();++i){ entries[i].key=static_cast<std::uint16_t>(i); entries[i].binding.count=1; entries[i].binding.taps[0]=key(5); }
	std::array<std::uint8_t,1040> dance{};
	CHECK(saveDanceImage(map,board,entries.data(),32,dance.data(),dance.size()) && codec.pack(board,old,dance.data(),dance.size(),image));
	CHECK(codec.view(board,image.data(),image.size(),v) && v.danceSize==dance.size() && std::equal(dance.begin(),dance.end(),v.dance));
	const auto full=image;
	CHECK(codec.pack(board,old,v.dance,v.danceSize,image) && image==full);
	std::array<DanceEntry,32> loaded{};
	CHECK(loadDanceImage(map,board,dance.data(),dance.size(),loaded.data(),loaded.size(),n) && n==32 && loaded[31].key==31);
	std::array<std::uint8_t,1072> over{};
	CHECK(saveDanceImage(map,board,entries.data(),33,over.data(),over.size()) && !codec.pack(board,old,over.data(),over.size(),image) && image==full);
	dance[15]=1; imageWrite32(dance.data()+dance.size()-4,keymapCrc(dance.data(),dance.size()-4));
	CHECK(!codec.pack(board,old,dance.data(),dance.size(),image) && image==full);
	const HistoryCapacityGeometry g{Codec::ImageBytes,64,32,256,4096,40960};
	CHECK(estimateHistoryCapacity(g,3,3).status==HistoryCapacityStatus::Fits && estimateHistoryCapacity(g,0,10).status==HistoryCapacityStatus::Fits && estimateHistoryCapacity(g,0,11).status==HistoryCapacityStatus::Insufficient);
}
int main(){ testConfigurationImage(); std::cout<<"history configuration image tests PASS\n"; }
