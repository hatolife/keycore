#include <history_complete_configuration_image.hpp>
#include <fstream>
#include <iostream>
#include <cstdlib>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// Pythonの移行画像を製品と同じKCHI/KCIX Codecで検証し、再生成する。
void testMigration(const char* path,unsigned expected,unsigned term,unsigned debounce){
	constexpr std::uint32_t board=0x53533434;
	constexpr std::uint64_t reserved=(1ull<<18)|(1ull<<20)|(1ull<<21);
	using Codec=HistoryCompactSnapshot<896,32,10>;
	using Complete=HistoryCompleteConfigurationImage<Codec>;
	Complete::Image image{},encoded{};
	std::ifstream file(path,std::ios::binary); CHECK(file.read(reinterpret_cast<char*>(image.data()),image.size()) && file.peek()==std::char_traits<char>::eof());
	std::array<Action,220> actions{}; DynamicKeymap map(actions.data(),44,5); Codec codec(map,reserved); Codec::Entry entry{}; InputExtensionsConfig c{};
	CHECK(Complete::view(codec,board,image,c,entry) && c.tappingTerm==term && c.debounceMs==debounce);
	CHECK(c.comboCount==1 && c.comboTerm==50 && c.combos[0].keys==3 && c.combos[0].layers==31 && c.combos[0].action.usage==8);
	CHECK(c.macroKey==2 && c.stepCount==6 && c.steps[0].op==MacroOp::Press && c.steps[0].mods==1 && c.steps[2].op==MacroOp::Wait && c.steps[2].ms==10);
	CHECK(c.triggerCount==2 && c.triggers[0].key==3 && c.triggers[0].mods==2 && c.triggers[1].key==4 && c.triggers[1].layer==2);
	CHECK(c.overrideCount==expected && (expected==1 || expected==2));
	for(std::size_t i=0;i<c.overrideCount;++i){ CHECK(c.overrides[i].trigger==7 && c.overrides[i].replacement==9 && c.overrides[i].layers==31); }
	CHECK(c.overrides[0].required==2);
	if(expected==2){ CHECK(!c.overrides[0].suppress && c.overrides[1].required==32 && !c.overrides[1].suppress); }
	CHECK(loadKeymap(map,board,entry.keymap,Codec::KeymapSize));
	std::array<DanceEntry,32> dance{}; std::size_t count=0; CHECK(loadDanceImage(map,board,entry.dance,entry.danceSize,dance.data(),dance.size(),count) && count==1 && dance[0].key==5);
	CHECK(Complete::encode(codec,board,entry,c,encoded) && encoded==image);
	image.back()=1; CHECK(!Complete::view(codec,board,image,c,entry));
}
int main(int argc,char** argv){ CHECK(argc>=2 && argc<=5); testMigration(argv[1],argc>=3?2:1,argc>=4?std::strtoul(argv[3],nullptr,10):0,argc==5?std::strtoul(argv[4],nullptr,10):0); }
