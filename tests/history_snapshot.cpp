#include <history_snapshot.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Snapshot=HistorySnapshot<896,6>;
// この試験は形式検査を対象とし、実KCKM検証器の代わりに固定長の模擬画像を検証する。
bool validate(std::uint32_t board,const std::uint8_t* p,std::size_t size){ return board==42 && size==896 && p[0]==42 && p[895]==17; }
void testSnapshot(){
	const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
	Snapshot s,t; Snapshot::Payload payload{},copy{}; Snapshot::Image legacy{};
	legacy.front()=42; legacy.back()=17;
	CHECK(s.importLegacy(legacy,42,{3,3},g,validate));
	CHECK(s.encode(payload,42,g,validate)); CHECK(t.decode(payload,42,g,validate)); CHECK(t.encode(copy,42,g,validate) && copy==payload);
	CHECK(t.count==1 && t.board==42 && t.revision==1 && t.entries[0].info.active && t.entries[0].image==legacy);
	s.entries[1]=s.entries[0]; s.entries[1].info={2,HistoryEntryKind::History,false,true,false}; s.entries[1].nameLength=1; s.entries[1].name[0]='A'; s.count=2;
	CHECK(s.encode(payload,42,g,validate)); CHECK(t.decode(payload,42,g,validate)); CHECK(t.encode(copy,42,g,validate) && copy==payload);
	CHECK(t.entries[1].info.protectedEntry && t.entries[1].name[0]=='A');
	for(auto i:{0u,3u,4u,20u,24u,28u,32u+4,32u+6,32u+40,32u+64,32u+960+5,32u+960+9,32u+2*960}){
		copy=payload; copy[i]=0xff; CHECK(!t.decode(copy,42,g,validate) && t.count==0);
	}
	CHECK(!t.decode(payload,43,g,validate));
	auto small=g; small.reservedBytes=8192; CHECK(!t.decode(payload,42,small,validate));
	CHECK(!t.importLegacy(legacy,42,{1,1},small,validate));
	s.entries[1].info.id=1; CHECK(!s.encode(copy,42,g,validate)); s.entries[1].info.id=2;
	s.entries[1].info.active=true; CHECK(!s.encode(copy,42,g,validate)); s.entries[1].info.active=false;
	s.limits={0,1}; CHECK(!s.encode(copy,42,g,validate)); s.limits={3,3};
	legacy[0]=0; CHECK(!s.importLegacy(legacy,42,{3,3},g,validate) && s.count==0);
}
void testNames(){
	const HistoryCapacityGeometry g{896,64,32,256,4096,16384};
	Snapshot s,t; Snapshot::Image image{}; Snapshot::Payload original{},encoded{},bad{};
	image.front()=42; image.back()=17;
	CHECK(s.importLegacy(image,42,{3,3},g,validate));
	auto& e=s.entries[0]; e.nameLength=7; e.name={0xe5,0x90,0x8d,0xf0,0x9f,0xa6,0x9c};
	CHECK(s.encode(original,42,g,validate) && t.decode(original,42,g,validate) && t.entries[0].name==e.name);
	const std::array<std::array<std::uint8_t,4>,10> invalid{{{{0,0,0,0}},{{0x1f,0,0,0}},{{0x7f,0,0,0}},{{0xc2,0x85,0,0}},{{0x80,0,0,0}},{{0xc0,0x80,0,0}},{{0xe0,0x80,0x80,0}},{{0xed,0xa0,0x80,0}},{{0xf4,0x90,0x80,0x80}},{{0xe5,0x90,0,0}}}};
	const std::array<std::uint8_t,10> lengths{{1,1,1,2,1,2,3,3,4,2}};
	for(std::size_t i=0;i<invalid.size();++i){
		e.name.fill(0); std::copy(invalid[i].begin(),invalid[i].end(),e.name.begin()); e.nameLength=lengths[i];
		encoded.fill(0x5a); CHECK(!s.encode(encoded,42,g,validate) && std::all_of(encoded.begin(),encoded.end(),[](std::uint8_t b){ return b==0x5a; }));
		bad=original; bad[32+5]=e.nameLength; std::copy(e.name.begin(),e.name.end(),bad.begin()+32+8);
		CHECK(!t.decode(bad,42,g,validate) && !t.board && !t.revision && !t.count);
	}
	e.name.fill('x'); e.nameLength=32; CHECK(s.encode(encoded,42,g,validate) && t.decode(encoded,42,g,validate));
	e.nameLength=33; CHECK(!s.encode(encoded,42,g,validate));
	e.nameLength=31; CHECK(!s.encode(encoded,42,g,validate));
}
int main(){ testSnapshot(); testNames(); std::cout<<"history snapshot tests PASS\n"; }
