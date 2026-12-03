#include "board.hpp"
#include "entropy/capture_control.h"
#include "entropy/rng_service.h"
#include <configuration.hpp>
#include <pico/stdlib.h>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
extern "C" { uint8_t ITF_HID_KB=1; void keycore_keyboard_task(); void keycore_config_set(const uint8_t*,uint16_t); uint16_t keycore_config_get(uint8_t*,uint16_t); }
namespace {
bool dir[30]{},pressed=false,busy=false,approval=false,mounted=true,ready=true;
std::uint32_t now=0,generation=1;
unsigned nonempty=0,mixes=0;
}
bool remoteRaw=true;
extern "C" std::uint32_t keycore_usb_generation(){ return generation; }
extern "C" bool is_busy(){ return busy; }
extern "C" bool is_req_button_pending(){ return approval; }
extern "C" int keycore_rng_available(){ return 0; }
extern "C" int keycore_rng_supplement(const std::uint8_t* data,std::size_t size){ CHECK(data && size==32); ++mixes; return 0; }
void gpio_init(unsigned p){ CHECK(p<30); dir[p]=false; }
void gpio_set_dir(unsigned p,bool value){ CHECK(p<30); dir[p]=value; }
void gpio_pull_up(unsigned){}
void gpio_disable_pulls(unsigned){}
void gpio_put(unsigned,bool){}
bool gpio_get(unsigned p){ return !(p==ss44::ColPins[0] && dir[ss44::RowPins[0]] && pressed); }
void busy_wait_us_32(unsigned){}
std::uint32_t get_absolute_time(){ return now; }
std::uint64_t time_us_64(){ return std::uint64_t(now)*1000u; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return false; }
bool tud_hid_n_ready(std::uint8_t){ return ready; }
bool tud_hid_n_keyboard_report(std::uint8_t,std::uint8_t,std::uint8_t mods,const std::uint8_t* keys){ if(mods || keys[0]){ ++nonempty; } return true; }
bool tud_task_event_ready(){ return false; }
void advance(unsigned duration){ for(unsigned i=0;i<duration;++i){ ++now; keycore_keyboard_task(); } }
void begin(){ for(unsigned i=0;i<100 && !keycore_entropy_capture_begin();++i){ advance(1); } CHECK(keycore_entropy_capture_blocked()); }
void testMaster(){
	CHECK(!keycore_entropy_capture_begin()); advance(90);
	approval=true; CHECK(!keycore_entropy_capture_begin()); approval=false;
	begin();
	for(unsigned i=0;i<10;++i){ pressed=!pressed; advance(60+i); }
	CHECK(nonempty==0 && keycore_entropy_capture_finish() && mixes==1);
	ConfigPacket p{},r{}; p[0]=1; p[1]=1; p[2]=9;
	keycore_config_set(p.data(),p.size()); CHECK(keycore_config_get(r.data(),r.size())==0);
	remoteRaw=false; advance(120); CHECK(keycore_entropy_capture_blocked() && nonempty==0);
	remoteRaw=true; advance(120); CHECK(!keycore_entropy_capture_blocked() && nonempty==0);
	pressed=true; advance(100); pressed=false; advance(100); CHECK(nonempty>0);
	const auto normal=nonempty; begin(); pressed=true; advance(60); ++generation; mounted=false; advance(60);
	CHECK(keycore_entropy_capture_blocked() && !keycore_entropy_capture_finish() && mixes==1);
	mounted=true; advance(120); CHECK(keycore_entropy_capture_blocked()); pressed=false; advance(180);
	CHECK(!keycore_entropy_capture_blocked() && nonempty==normal);
}
int main(){ testMaster(); std::cout<<"SS44 entropy master integration PASS\n"; }
