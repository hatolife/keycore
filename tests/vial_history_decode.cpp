#include <history_configuration_image.hpp>
#include <fstream>
#include <iostream>
#include <cstdlib>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// PythonのVial移行で生成したKCHIを製品と同じCodecで検証する。
void testMigration(const char* path){
	constexpr std::uint32_t board=0x53533434;
	using Codec=HistoryConfigurationImage<896,32>;
	Codec::Image image{};
	std::ifstream file(path,std::ios::binary);
	CHECK(file.read(reinterpret_cast<char*>(image.data()),image.size()) && file.peek()==std::char_traits<char>::eof());
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); Codec codec(map); Codec::View view{};
	CHECK(codec.view(board,image.data(),image.size(),view));
	CHECK(loadKeymap(map,board,view.keymap,view.keymapSize));
	std::array<DanceEntry,32> entries{}; std::size_t count=0;
	CHECK(loadDanceImage(map,board,view.dance,view.danceSize,entries.data(),entries.size(),count) && count==2);
	for(std::size_t i=0;i<count;++i){
		const auto& e=entries[i]; const auto& b=e.binding; Action a{};
		CHECK(e.layer==i && e.key==42+i && map.get(e.layer,e.key,a) && emptyDanceAction(a));
		CHECK(b.count==2 && b.term==175 && b.multiHoldMask==1 && b.taps[0].usage==4 && b.taps[1].usage==5 && b.hold.usage==4 && b.multiHolds[0].usage==6);
	}
	Codec::Legacy keymap{}; CHECK(saveKeymap(map,board,keymap.data(),keymap.size()));
	std::array<std::uint8_t,80> dance{}; CHECK(saveDanceImage(map,board,entries.data(),count,dance.data(),dance.size()));
	Codec::Image encoded{}; CHECK(codec.pack(board,keymap,dance.data(),dance.size(),encoded) && encoded==image);
	image.back()=1; CHECK(!codec.view(board,image.data(),image.size(),view));
}
int main(int argc,char** argv){ CHECK(argc==2); testMigration(argv[1]); }
