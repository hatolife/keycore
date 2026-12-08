#include <keycore/input_extensions_image.hpp>
#include <cstdlib>
#include <iostream>
#include <string>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
constexpr std::uint32_t Board=0x53533434;
constexpr std::uint64_t Reserved=(1ull<<18)|(1ull<<20)|(1ull<<21);
using Bytes=std::array<std::uint8_t,InputExtensionsImage::MaxBytes>;
InputExtensionsConfig example(){
	InputExtensionsConfig c; c.comboCount=1; c.combos[0]={(1ull<<1)|(1ull<<42),1,key(104,2)};
	c.stepCount=3; c.macroKey=23; c.steps[0]={MacroOp::Press,105}; c.steps[1]={MacroOp::Wait,0,0,20}; c.steps[2]={MacroOp::Release,105};
	c.triggerCount=1; c.triggers[0]={30,2,1,1000}; c.overrideCount=1; c.overrides[0]={11,2,0,2,106,0,1}; return c;
}
void testRoundTrip(){
	const auto c=example(); Bytes bytes{},again{}; InputExtensionsConfig out;
	const auto n=InputExtensionsImage::size(c); CHECK(n==78); CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n));
	CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out)); CHECK(out.combos[0].keys==c.combos[0].keys && out.steps[1].ms==20 && out.triggers[0].timeout==1000 && out.overrides[0].replacement==106);
	CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,out,again.data(),n) && bytes==again);
	for(std::size_t i=0;i<n;++i){ auto bad=bytes; bad[i]^=1; CHECK(!InputExtensionsImage::decode(Board,44,5,Reserved,bad.data(),n,out)); CHECK(!out.comboCount && !out.stepCount && !out.triggerCount && !out.overrideCount); }
	for(std::size_t i=0;i<n;++i){ CHECK(!InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),i,out)); }
	CHECK(!InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n+1,out)); CHECK(!InputExtensionsImage::decode(Board+1,44,5,Reserved,bytes.data(),n,out));
	for(auto pos:{7u,18u,34u,39u,57u,68u}){ auto bad=bytes; bad[pos]=1; imageWrite32(bad.data()+n-4,keymapCrc(bad.data(),n-4)); CHECK(!InputExtensionsImage::decode(Board,44,5,Reserved,bad.data(),n,out)); }
}
void testTappingTerm(){
	auto c=example(); Bytes bytes{},again{}; InputExtensionsConfig out;
	const auto n=InputExtensionsImage::size(c); CHECK(n==78);
	for(auto term:{1u,240u,10000u}){
		c.tappingTerm=term; CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==3 && read16(bytes.data()+18)==term);
		CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && out.tappingTerm==term);
		CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,out,again.data(),n) && bytes==again);
	}
	for(auto term:{0u,10001u}){ auto bad=bytes; write16(bad.data()+18,term); imageWrite32(bad.data()+n-4,keymapCrc(bad.data(),n-4)); CHECK(!InputExtensionsImage::decode(Board,44,5,Reserved,bad.data(),n,out) && !out.tappingTerm); }
	c.tappingTerm=10001; CHECK(!InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n));
	c.tappingTerm=0; CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==1 && !read16(bytes.data()+18));
	CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && !out.tappingTerm);
}
void testDebounce(){
	auto c=example(); Bytes bytes{},again{}; InputExtensionsConfig out;
	const auto n=InputExtensionsImage::size(c);
	for(auto delay:{1u,5u,100u}){ c.debounceMs=delay; c.tappingTerm=240; CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==4 && bytes[7]==delay); CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && out.debounceMs==delay && out.tappingTerm==240); CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,out,again.data(),n) && bytes==again); }
	for(auto delay:{0u,101u}){ auto bad=bytes; bad[7]=delay; imageWrite32(bad.data()+n-4,keymapCrc(bad.data(),n-4)); CHECK(!InputExtensionsImage::decode(Board,44,5,Reserved,bad.data(),n,out) && !out.debounceMs); }
	c.debounceMs=101; CHECK(!InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n));
	c.debounceMs=0; CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==3 && !bytes[7]); CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && !out.debounceMs);
	c.debounceMs=5; c.tappingTerm=0; CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==4 && !read16(bytes.data()+18)); CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && out.debounceMs==5 && !out.tappingTerm);
}
void testTapOnPress(){
	auto c=example(); Bytes bytes{},again{}; InputExtensionsConfig out; c.tapOnPress=true;
	const auto n=InputExtensionsImage::size(c);
	for(auto delay:{0u,1u,100u}){ c.debounceMs=delay; CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==5 && bytes[7]==(128u|delay)); CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && out.tapOnPress && out.debounceMs==delay); CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,out,again.data(),n) && bytes==again); }
	for(auto flag:{0u,100u,127u,229u,255u}){ auto bad=bytes; bad[7]=static_cast<std::uint8_t>(flag); imageWrite32(bad.data()+n-4,keymapCrc(bad.data(),n-4)); CHECK(!InputExtensionsImage::decode(Board,44,5,Reserved,bad.data(),n,out) && !out.tapOnPress); }
	for(auto version:{1u,2u,3u,4u,6u}){ auto bad=bytes; bad[4]=static_cast<std::uint8_t>(version); imageWrite32(bad.data()+n-4,keymapCrc(bad.data(),n-4)); CHECK(!InputExtensionsImage::decode(Board,44,5,Reserved,bad.data(),n,out) && !out.tapOnPress); }
	c.tapOnPress=false; CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==4 && bytes[7]==100); CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && !out.tapOnPress);
}
void testPolicy(){
	auto c=example(); Bytes bytes{}; const auto n=InputExtensionsImage::size(c); bytes.fill(0xaa); const auto before=bytes;
	c.triggers[0].key=23; CHECK(!InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes==before);
	c=example(); c.combos[0].keys|=Reserved; CHECK(!validateInputExtensions(c,44,5,Reserved));
	c=example(); c.triggers[0].key=20; CHECK(!validateInputExtensions(c,44,5,Reserved));
	c=example(); c.macroKey=42; CHECK(!validateInputExtensions(c,44,5,Reserved));
	c=example(); c.steps[2].usage=106; CHECK(!validateInputExtensions(c,44,5,Reserved));
	c=example(); c.overrides[0].layers=32; CHECK(!validateInputExtensions(c,44,5,Reserved));
	c=example(); c.comboCount=2; c.combos[1]=c.combos[0]; CHECK(!validateInputExtensions(c,44,5,Reserved));
	c=example(); c.triggers[0].timeout=60001; CHECK(!validateInputExtensions(c,44,5,Reserved));
	c=example(); c.stepCount=0; CHECK(!validateInputExtensions(c,44,5,Reserved));
	c=example(); c.comboCount=17; CHECK(!InputExtensionsImage::size(c)); CHECK(!validateInputExtensions(c,44,5,Reserved));
}
void testMultipleMacros(){
	auto c=example(); c.macroKey=64; c.macroCount=2; c.macros[0]={23,3}; c.macros[1]={24,2}; c.steps[3]={MacroOp::Press,6}; c.steps[4]={MacroOp::Release,6}; c.stepCount=5;
	Bytes bytes{},again{}; InputExtensionsConfig out; const auto n=InputExtensionsImage::size(c);
	CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==2 && bytes[39]==24 && bytes[57]==25);
	CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && out.macroCount==2 && out.macros[1].key==24 && out.macros[1].count==2);
	CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,out,again.data(),n) && bytes==again);
	for(auto marker:{0u,19u,24u,45u}){ auto bad=bytes; bad[39]=static_cast<std::uint8_t>(marker); imageWrite32(bad.data()+n-4,keymapCrc(bad.data(),n-4)); if(marker==24){ continue; } CHECK(!InputExtensionsImage::decode(Board,44,5,Reserved,bad.data(),n,out) && !out.macroCount); }
	c.macros[1].key=23; CHECK(!validateInputExtensions(c,44,5,Reserved)); c.macros[1].key=24; c.macros[0].count=2; c.macros[1].count=3; CHECK(!validateInputExtensions(c,44,5,Reserved));
}
void testTimingWithMultipleMacros(){
	InputExtensionsConfig c,out; Bytes bytes{},again{};
	c.tappingTerm=240; c.macroCount=2; c.macros[0]={22,2}; c.macros[1]={23,2}; c.stepCount=4;
	for(std::size_t i=0;i<4;i+=2){ c.steps[i]={MacroOp::Press,4}; c.steps[i+1]={MacroOp::Release,4}; }
	const auto n=InputExtensionsImage::size(c); CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==3);
	CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && out.tappingTerm==240 && out.macroCount==2 && out.macros[1].key==23);
	CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,out,again.data(),n) && bytes==again);
	c.debounceMs=5; CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,bytes.data(),n) && bytes[4]==4);
	CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,bytes.data(),n,out) && out.debounceMs==5 && out.tappingTerm==240 && out.macroCount==2);
	CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,out,again.data(),n) && bytes==again);
}
void testCapacity(){
	InputExtensionsConfig c,out; Bytes bytes{}; CHECK(InputExtensionsImage::size(c)==24); CHECK(InputExtensionsImage::encode(Board,64,32,0,c,bytes.data(),24)); CHECK(InputExtensionsImage::decode(Board,64,32,0,bytes.data(),24,out));
	c.comboCount=16; for(std::size_t i=0;i<16;++i){ c.combos[i]={3ull<<(2*i),1,key(4)}; }
	c.stepCount=64; c.macroKey=63; for(std::size_t i=0;i<64;i+=2){ c.steps[i]={MacroOp::Press,4}; c.steps[i+1]={MacroOp::Release,4}; }
	c.triggerCount=8; for(std::size_t i=0;i<8;++i){ c.triggers[i]={32+i,1,31,60000}; }
	c.overrideCount=32; for(std::size_t i=0;i<32;++i){ c.overrides[i]={4,1,0,1,5,0,1u<<i}; }
	CHECK(InputExtensionsImage::size(c)==bytes.size()); CHECK(InputExtensionsImage::encode(Board,64,32,0,c,bytes.data(),bytes.size())); CHECK(InputExtensionsImage::decode(Board,64,32,0,bytes.data(),bytes.size(),out)); CHECK(out.macroKey==63 && out.overrideCount==32);
}
int main(int argc,char** argv){
	if(argc==2){
		auto c=example(); const std::string mode=argv[1]; if(mode=="--record-tap" || mode=="--stdin-tap"){ c.tapOnPress=true; c.debounceMs=5; c.tappingTerm=240; } Bytes expected{},input{}; const auto n=InputExtensionsImage::size(c); CHECK(InputExtensionsImage::encode(Board,44,5,Reserved,c,expected.data(),n));
		if((mode=="--record" || mode=="--record-tap")){ std::cout.write(reinterpret_cast<const char*>(expected.data()),n); return std::cout?0:1; }
		if((mode=="--stdin" || mode=="--stdin-tap")){ InputExtensionsConfig decoded; std::cin.read(reinterpret_cast<char*>(input.data()),n); CHECK(std::cin.gcount()==static_cast<std::streamsize>(n) && std::cin.peek()==std::char_traits<char>::eof()); CHECK(InputExtensionsImage::decode(Board,44,5,Reserved,input.data(),n,decoded) && input==expected); std::cout<<"JS → C++ KCIX PASS\n"; return 0; }
		return 2;
	}
	testRoundTrip(); testTappingTerm(); testDebounce(); testTapOnPress(); testPolicy(); testMultipleMacros(); testTimingWithMultipleMacros(); testCapacity(); std::cout<<"KCIX PASS\n";
}
