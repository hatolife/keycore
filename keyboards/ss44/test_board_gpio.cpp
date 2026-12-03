#include "matrix_gpio.hpp"
#include "runtime.hpp"
#include "default_keymap.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
static bool outputs[30]{},levels[30]{},pulls[30]{},raw[Rows][Cols]{};
static unsigned waits=0;
void gpio_init(unsigned p){ outputs[p]=false; levels[p]=false; pulls[p]=false; }
void gpio_set_dir(unsigned p,bool v){ outputs[p]=v; if(v){ CHECK(!levels[p]); unsigned n=0; for(auto r:RowPins){ n+=outputs[r]; } CHECK(n==1); } }
void gpio_disable_pulls(unsigned p){ pulls[p]=false; }
void gpio_put(unsigned p,bool v){ levels[p]=v; }
void gpio_pull_up(unsigned p){ pulls[p]=true; }
bool gpio_get(unsigned p){ std::size_t r=Rows,c=Cols; for(std::size_t i=0;i<Rows;++i){ if(outputs[RowPins[i]]){ r=i; } } for(std::size_t i=0;i<Cols;++i){ if(ColPins[i]==p){ c=i; } } CHECK(r<Rows && c<Cols && pulls[p]); return !raw[r][c]; }
void busy_wait_us_32(std::uint32_t n){ CHECK(n==30); ++waits; }
void testGpio(){
	MatrixGpio gpio; Slave slave; gpio.init(); for(auto c:ColPins){ CHECK(!outputs[c] && pulls[c]); }
	raw[0][5]=raw[3][5]=raw[3][3]=true; gpio.scan(slave,0,50); gpio.scan(slave,50,50); CHECK(waits==8);
	CHECK(slave.keys()[5] && slave.keys()[21]); unsigned count=0; for(bool k:slave.keys()){ count+=k; } CHECK(count==2); for(auto r:RowPins){ CHECK(!outputs[r] && !pulls[r]); }
	auto map=defaultKeymap(); CHECK(map[5].usage==20 && map[5].dual && map[5].layer==3); CHECK(map[22].usage==47); CHECK(map[21].usage==0x8b); CHECK(map[43].usage==0x8a); CHECK(map[KeyCount+22+2*6+2].usage==50); CHECK(map[3*KeyCount+17].usage==0);
	Master master(map,300,24,60); master.remote({0,true,0}); CHECK(master.report()==Report{}); master.remote({22,true,0}); CHECK(master.report().keys[0]==47); master.remote({22,false,1,true}); CHECK(master.report()==Report{});
}
int main(){ testGpio(); std::cout<<"SS44 GPIO/default map tests PASS\n"; }
