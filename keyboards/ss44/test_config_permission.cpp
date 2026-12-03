#include "config_permission.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testPermission(){
	ConfigPermission permit; using Pin=ConfigPinState;
	std::uint32_t now=0,generation=1; bool connected=true,authIdle=true;
	auto sample=[&](Pin state){ return permit.sample(generation,connected,authIdle,state,now); };
	auto held=[&](Pin state,bool final){ for(unsigned i=0;i<5;++i){ CHECK(sample(state)==(i==4 && final)); now+=5; } };
	auto rearm=[&](){ held(Pin::Pressed,false); held(Pin::Released,false); held(Pin::Pressed,true); };
	rearm(); CHECK(sample(Pin::Pressed)); CHECK(!sample(Pin::Released)); held(Pin::Released,false); held(Pin::Pressed,true);
	++generation; rearm();
	connected=false; CHECK(!sample(Pin::Pressed)); connected=true; rearm();
	authIdle=false; CHECK(!sample(Pin::Pressed)); authIdle=true; rearm();
	CHECK(!sample(Pin::Unavailable)); rearm();
	CHECK(!sample(static_cast<Pin>(99))); rearm();
	now+=6; rearm();
	permit.reset(); now=0xfffffff0u; rearm();
}
int main(){ testPermission(); std::cout<<"SS44 configuration permission PASS\n"; }
