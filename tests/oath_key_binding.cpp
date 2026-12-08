#include "key_binding.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
int main(){
	OathKeyBindings<2> map; const std::uint64_t id=9007199254740993ull;
	CHECK(map.set(0,63,id) && map.set(1,0,7)); CHECK(!map.set(0,0,8) && !map.set(32,0,1) && !map.set(0,64,1));
	CHECK(map.lookup(0,63)==id && map.lookup(1,0)==7 && !map.lookup(0,0)); const auto g=map.generation(); CHECK(map.set(0,63,id) && map.generation()==g);
	OathPhysicalTrigger trigger; OathPhysicalContext c{1,1,g,0}; std::uint64_t now=0; const auto bit=std::uint64_t{1}<<63;
	auto sample=[&](std::uint64_t keys,bool eligible=true){ return trigger.sample(map,c,keys,++now,eligible); };
	CHECK(!sample(bit).id && !sample(0).id); CHECK(!sample(bit).id && !sample(bit).id); auto result=sample(0); CHECK(result.id==id && result.key==63 && result.context==c); CHECK(!sample(0).id);
	CHECK(!sample(bit).id && !sample(bit|1).id && !sample(bit).id && !sample(0).id);
	CHECK(!sample(bit).id); ++c.lease; CHECK(!sample(bit).id && !sample(0).id); CHECK(!sample(bit).id && sample(0).id==id);
	CHECK(!sample(bit).id); c.layer=1; CHECK(!sample(0).id); CHECK(!sample(1).id && sample(0).id==7);
	CHECK(!sample(1).id); CHECK(map.set(1,0,8)); c.binding=map.generation(); CHECK(!sample(0).id); CHECK(!sample(1).id && sample(0).id==8);
	CHECK(!sample(1).id && !sample(1,false).id && !sample(0).id); CHECK(!sample(1).id); now+=101; CHECK(!sample(0).id);
	CHECK(!sample(1).id); for(unsigned i=0;i<51;++i){ now+=98; CHECK(!sample(1).id); } CHECK(!sample(0).id);
	CHECK(map.set(1,0,0) && !map.lookup(1,0) && map.set(0,5,11)); CHECK(!map.lookup(1,0));
	std::cout<<"OATH physical binding PASS\n";
}
