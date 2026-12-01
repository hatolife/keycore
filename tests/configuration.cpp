#include <keymap_image.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
#include <random>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testProtocol(){
	Action actions[88]{}; DynamicKeymap map(actions,44,2); Configuration config(map);
	ConfigPacket req{}; req[0]=1; req[1]=1; req[2]=42;
	auto res=config.process(req); CHECK(res[3]==0 && res[2]==42 && read16(&res[4])==44 && res[6]==2 && res[8]==0);
	req[1]=3; write16(&req[4],43); req[6]=1; encodeAction(&req[8],key(4,2));
	CHECK(config.process(req)[3]==4); CHECK(config.process(req,true,false)[3]==5); CHECK(actions[87].usage==0);
	CHECK(config.process(req,true,true)[3]==0); CHECK(actions[87].usage==4 && actions[87].mods==2);
	req[1]=2; for(unsigned i=8;i<12;++i){ req[i]=0; } res=config.process(req); CHECK(res[3]==0 && res[8]==4 && res[9]==2);
	req[1]=3; req[8]=4; req[11]=4; CHECK(config.process(req,true,true)[3]==2); CHECK(actions[87].mods==2);
	req[11]=0; req[8]=0xe0; CHECK(config.process(req,true,true)[3]==2);
	write16(&req[4],44); req[8]=4; CHECK(config.process(req,true,true)[3]==2);
	req[0]=2; CHECK(config.process(req,true,true)[3]==1); req[0]=1; req[1]=99; CHECK(config.process(req,true,true)[3]==3);
	std::mt19937 gen(123); for(unsigned i=0;i<10000;++i){ for(auto& v:req){ v=static_cast<uint8_t>(gen()); } config.process(req,false,true); } CHECK(actions[87].usage==4 && actions[87].mods==2);
}
void testImage(){
	Action original[]={key(4),key(5,2),transparent(),Action{6,0,1,true,false}};
	Action target[4]{}; DynamicKeymap a(original,2,2),b(target,2,2); std::vector<uint8_t> image(keymapImageSize(a));
	CHECK(keymapCrc(reinterpret_cast<const uint8_t*>("123456789"),9)==0xcbf43926u);
	CHECK(saveKeymap(a,123,image.data(),image.size())); CHECK(!loadKeymap(b,124,image.data(),image.size())); CHECK(!loadKeymap(b,123,image.data(),image.size()-1));
	CHECK(loadKeymap(b,123,image.data(),image.size())); CHECK(target[0].usage==4 && target[1].mods==2 && target[2].transparent && target[3].dual);
	auto bad=image; bad[12]=9; CHECK(!loadKeymap(b,123,bad.data(),bad.size())); CHECK(target[0].usage==4);
	bad[24]=1; imageWrite32(bad.data()+bad.size()-4,keymapCrc(bad.data(),bad.size()-4)); CHECK(!loadKeymap(b,123,bad.data(),bad.size())); CHECK(target[0].usage==4);
	for(std::size_t i=0;i<image.size();++i){ bad=image; bad[i]^=1; CHECK(!loadKeymap(b,123,bad.data(),bad.size())); }
}
int main(){ testProtocol(); testImage(); std::cout<<"configuration tests PASS\n"; }
