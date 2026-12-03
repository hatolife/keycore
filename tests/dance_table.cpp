#include <dance_table.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testTable(){
	Action actions[]={key(4),key(5),key(6),transparent(),key(7),transparent(),key(8),transparent(),transparent()};
	DynamicKeymap map(actions,3,3); LayerMap layers(actions,3,3);
	DanceEntry entries[]{{0,0,{{key(20),{},{}},key(21),1}},{1,0,{{key(22),{},{}},key(23),1}},{2,0,{{key(24),{},{}},key(25),1}},{2,1,{{key(26),{},{}},key(27),1}}};
	std::array<std::uint8_t,144> image{}; CHECK(saveDanceImage(map,7,entries,4,image.data(),image.size()));
	DanceTable<4> table; DanceTable<3> small;
	CHECK(!table.apply(map,7,image.data(),image.size(),false,true)); CHECK(!table.apply(map,7,image.data(),image.size(),true,false)); CHECK(!small.apply(map,7,image.data(),image.size(),true,true)); CHECK(table.count()==0 && !table.resolve(layers,0).valid());
	CHECK(table.apply(map,7,image.data(),image.size(),true,true) && table.count()==4); CHECK(table.resolve(layers,0).taps[0].usage==20 && table.resolve(layers,1).taps[0].usage==22 && table.resolve(layers,2).taps[0].usage==24);
	layers.hold(1,true); CHECK(table.resolve(layers,0).taps[0].usage==20); CHECK(!table.resolve(layers,1).valid()); CHECK(table.resolve(layers,2).taps[0].usage==26);
	layers.hold(2,true); CHECK(!table.resolve(layers,0).valid()); CHECK(!table.resolve(layers,1).valid()); CHECK(table.resolve(layers,2).taps[0].usage==26); CHECK(!table.resolve(layers,3).valid());
	layers.hold(1,false); CHECK(table.resolve(layers,2).taps[0].usage==24);
	auto bad=image; bad[20]^=1; CHECK(!table.apply(map,7,bad.data(),bad.size(),true,true) && table.count()==4);
	std::array<std::uint8_t,144> saved{}; CHECK(table.save(map,7,saved.data(),saved.size()) && saved==image);
	std::array<std::uint8_t,16> empty{}; CHECK(saveDanceImage(map,7,nullptr,0,empty.data(),empty.size())); CHECK(table.apply(map,7,empty.data(),empty.size(),true,true) && table.count()==0 && !table.resolve(layers,2).valid());
}
int main(){ testTable(); std::cout<<"dance table tests PASS\n"; }
