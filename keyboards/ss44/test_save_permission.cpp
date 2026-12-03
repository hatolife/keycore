#include "config_gpio.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Port {
	bool collision=false, valid=true, low=false;
	unsigned configurations=0, reads=0;
	bool conflict(){ return collision; }
	bool unclaimed(){ return true; }
	void configure(){ ++configurations; }
	bool owned(){ return valid; }
	bool pressed(){ ++reads; return low; }
};
void testGuard(){
	using Pin=ConfigPinState;
	for(unsigned mode=0;mode<7;++mode){
		Port port; ConfigGpio<Port> gpio(port); ConfigPermission permit;
		std::uint32_t now=0xfffffff0u, generation=1;
		bool connected=true, authIdle=true;
		auto sample=[&](){ return permit.sample(generation,connected,authIdle,gpio.sample(),now); };
		auto check=[&](){ return permit.check(generation,connected,authIdle,gpio.readOwned(),now); };
		CHECK(gpio.readOwned()==Pin::Unavailable && !port.configurations && !port.reads && !check());
		for(unsigned i=0;i<5;++i){ CHECK(!sample()); now+=5; }
		port.low=true; for(unsigned i=0;i<5;++i){ CHECK(sample()==(i==4)); now+=5; }
		CHECK(check()); CHECK(check()); CHECK(port.configurations==1);
		if(mode==0){ ++now; }
		if(mode==1){ ++generation; }
		if(mode==2){ connected=false; }
		if(mode==3){ authIdle=false; }
		if(mode==4){ port.low=false; }
		if(mode==5){ port.collision=true; }
		if(mode==6){ port.valid=false; }
		CHECK(!check()); connected=authIdle=port.low=port.valid=true; port.collision=false;
		CHECK(!check()); CHECK(!sample()); CHECK(port.configurations==1);
		if(mode>=5){ CHECK(gpio.readOwned()==Pin::Unavailable); }
	}
}
int main(){ testGuard(); std::cout<<"SS44 save permission tests PASS\n"; }
