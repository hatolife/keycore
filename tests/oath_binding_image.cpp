#include "binding_image.hpp"
#include "registry_index.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Bindings=OathKeyBindings<4>;
using Codec=OathBindingImage<4>;
constexpr OathBindingPolicy Policy{0x53533434u,5,44,0x3fffffu&~((1u<<18)|(1u<<20)|(1u<<21))};
void testImage(){
	Bindings source,dest; const std::uint64_t a=9007199254740993ull,b=UINT64_MAX;
	const auto exists=[&](std::uint64_t id){ return id==a || id==b; }; const auto permit=[](){ return true; };
	CHECK(source.set(2,4,b) && source.set(0,3,a) && source.set(1,1,a));
	Codec::Image image{}; CHECK(Codec::encode(source,Policy,exists,image));
	CHECK(image[0]=='K' && image[3]=='B' && image[4]==1 && image[12]==3 && image[14]==4);
	CHECK(image[16]==0 && image[17]==3 && image[18]==1 && image[24]==32 && image[26]==1 && image[27]==1 && image[36]==2 && image[37]==4);
	CHECK(dest.set(0,5,a)); const auto gen=dest.generation(); CHECK(Codec::decode(image.data(),image.size(),Policy,gen,exists,permit,dest));
	CHECK(dest.generation()==gen+1 && dest.lookup(0,3)==a && dest.lookup(1,1)==a && dest.lookup(2,4)==b && !dest.lookup(0,5));
	Codec::Image same{}; CHECK(Codec::encode(dest,Policy,exists,same) && image==same);
	const auto current=dest.generation();
	const auto reject=[&](const Codec::Image& candidate){ CHECK(!Codec::decode(candidate.data(),candidate.size(),Policy,current,exists,permit,dest)); CHECK(dest.generation()==current && dest.lookup(2,4)==b && dest.lookup(0,3)==a); };
	for(std::size_t i=0;i<Codec::Header;++i){ auto bad=image; bad[i]^=1; reject(bad); }
	for(std::size_t i=Codec::Header+Codec::EntryBytes*3;i<image.size();++i){ auto bad=image; bad[i]=1; reject(bad); }
	auto bad=image; bad[17]=18; reject(bad); bad=image; bad[17]=20; reject(bad); bad=image; bad[17]=22; reject(bad); bad=image; bad[16]=5; reject(bad);
	bad=image; bad[26]=0; bad[27]=3; reject(bad); bad=image; bad[18]=0; reject(bad);
	for(std::size_t i=0;i<image.size();++i){ CHECK(!Codec::decode(image.data(),i,Policy,current,exists,permit,dest)); }
	CHECK(!Codec::decode(nullptr,image.size(),Policy,current,exists,permit,dest)); CHECK(!Codec::decode(image.data(),image.size()+1,Policy,current,exists,permit,dest));
	CHECK(!Codec::decode(image.data(),image.size(),Policy,gen,exists,permit,dest));
	CHECK(!Codec::decode(image.data(),image.size(),Policy,current,[&](std::uint64_t id){ return id==a; },permit,dest));
	unsigned calls=0; CHECK(!Codec::decode(image.data(),image.size(),Policy,current,exists,[&](){ return ++calls==1; },dest) && calls==2 && dest.generation()==current);
	CHECK(Codec::decode(image.data(),image.size(),Policy,current,exists,permit,dest) && dest.generation()==current+1);
	CHECK(source.set(0,18,a)); CHECK(!Codec::encode(source,Policy,exists,same) && same==image);
	Bindings empty; Codec::Image cleared{}; CHECK(Codec::encode(empty,Policy,exists,cleared)); CHECK(Codec::decode(cleared.data(),cleared.size(),Policy,dest.generation(),exists,permit,dest) && !dest.lookup(0,3) && !dest.lookup(2,4));
}
void testRegistry(){
	OathRegistryIndex<2> index; std::uint64_t first=0,second=0; CHECK(index.insert(0,first)); Bindings map; CHECK(map.set(0,3,first));
	Codec::Image image{}; const auto exists=[&](std::uint64_t id){ return index.find(id)!=2; }; const auto permit=[](){ return true; };
	CHECK(Codec::encode(map,Policy,exists,image)); CHECK(index.erase(first) && index.insert(0,second) && second!=first);
	Bindings restored; CHECK(!Codec::decode(image.data(),image.size(),Policy,restored.generation(),exists,permit,restored) && !restored.lookup(0,3));
	CHECK(!Codec::encode(map,Policy,exists,image));
}
int main(){ testImage(); testRegistry(); std::cout<<"OATH binding image PASS\n"; }
