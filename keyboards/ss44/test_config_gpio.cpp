#include "config_gpio.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Port {
	bool collision=false, free=true, valid=true, low=false;
	unsigned configurations=0, reads=0;
	bool conflict(){ return collision; }
	bool unclaimed(){ return free; }
	void configure(){ ++configurations; }
	bool owned(){ return valid; }
	bool pressed(){ ++reads; return low; }
};
void testGpio(){
	using Pin=ConfigPinState;
	Port p; ConfigGpio<Port> gpio(p); ConfigPermission permit;
	CHECK(gpio.sample()==Pin::Released && p.configurations==1 && p.reads==1);
	for(unsigned t=0;t<=20;t+=5){ CHECK(!permit.sample(1,true,true,gpio.sample(),t)); }
	p.low=true;
	for(unsigned t=25;t<=45;t+=5){ CHECK(permit.sample(1,true,true,gpio.sample(),t)==(t==45)); }
	p.collision=true; const auto reads=p.reads;
	CHECK(!permit.sample(1,true,true,gpio.sample(),46)); p.collision=false;
	CHECK(gpio.sample()==Pin::Unavailable && p.configurations==1 && p.reads==reads);
	Port occupied; occupied.free=false; ConfigGpio<Port> busy(occupied);
	CHECK(busy.sample()==Pin::Unavailable); occupied.free=true; CHECK(busy.sample()==Pin::Unavailable && !occupied.configurations && !occupied.reads);
	Port led; led.collision=true; ConfigGpio<Port> blocked(led);
	CHECK(blocked.sample()==Pin::Unavailable && !led.configurations && !led.reads);
	Port lost; ConfigGpio<Port> changed(lost); CHECK(changed.sample()==Pin::Released); lost.valid=false;
	CHECK(changed.sample()==Pin::Unavailable); lost.valid=true; CHECK(changed.sample()==Pin::Unavailable && lost.configurations==1 && lost.reads==1);
	Port invalid; invalid.valid=false; ConfigGpio<Port> failed(invalid);
	CHECK(failed.sample()==Pin::Unavailable && invalid.configurations==1 && !invalid.reads);
}
int main(){ testGpio(); std::cout<<"SS44 config GPIO PASS\n"; }
