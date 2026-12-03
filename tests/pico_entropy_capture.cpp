#include "entropy/capture_control.h"
#include "entropy/timing_entropy.hpp"
#include <device/dcd.h>
#include <array>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
extern "C" { uint8_t ITF_HID_KB=1; void keycore_keyboard_task(void); void keycore_config_set(const uint8_t*,uint16_t); uint16_t keycore_config_get(uint8_t*,uint16_t); }
static std::uint32_t now=0;
static bool raw[6]={true,true,true,true,true,true},mounted=true,ready=true,busy=false,pending=false,rng=true;
static unsigned mixes=0;
static std::vector<std::uint8_t> reports;
static std::array<std::uint8_t,32> digest{};
void gpio_init(unsigned){}
void gpio_set_dir(unsigned,bool){}
void gpio_pull_up(unsigned){}
bool gpio_get(unsigned p){ return raw[p]; }
std::uint32_t get_absolute_time(){ return now; }
std::uint64_t time_us_64(){ return std::uint64_t(now)*1000; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return false; }
bool tud_hid_n_ready(uint8_t i){ CHECK(i==1); return ready; }
bool tud_hid_n_keyboard_report(uint8_t i,uint8_t id,uint8_t mods,const uint8_t* keys){ CHECK(i==1 && id==0 && mods==0); reports.push_back(keys[0]); return true; }
extern "C" bool is_busy(void){ return busy; }
extern "C" bool is_req_button_pending(void){ return pending; }
extern "C" int keycore_rng_available(void){ return rng?0:-1; }
extern "C" int keycore_rng_supplement(const uint8_t* bytes,std::size_t size){ CHECK(size==digest.size()); std::copy_n(bytes,size,digest.begin()); ++mixes; return rng?0:-1; }
void step(unsigned elapsed=5){ now+=elapsed; keycore_keyboard_task(); }
void edge(bool pressed){ raw[4]=!pressed; step(); step(); }
void resume(){ for(unsigned i=0;i<7;++i){ step(); } CHECK(!keycore_entropy_capture_blocked()); }
void testCapture(){
	step(); CHECK(reports.size()==1 && reports.back()==0);
	ready=false; CHECK(!keycore_entropy_capture_begin()); ready=true;
	busy=true; CHECK(!keycore_entropy_capture_begin()); busy=false;
	pending=true; CHECK(!keycore_entropy_capture_begin()); pending=false;
	rng=false; CHECK(!keycore_entropy_capture_begin()); rng=true;
	raw[5]=false; CHECK(!keycore_entropy_capture_begin()); raw[5]=true;
	CHECK(keycore_entropy_capture_begin()); const auto n=reports.size();
	std::array<uint8_t,16> req{}; req[0]=1; req[1]=1; keycore_config_set(req.data(),req.size()); CHECK(keycore_config_get(req.data(),req.size())==0);
	TimingEntropy expected; CHECK(expected.start());
	for(unsigned i=0;i<9;++i){ edge(i%2==0); CHECK(expected.physicalEdge(time_us_64())); }
	CHECK(reports.size()==n && keycore_entropy_capture_finish() && mixes==1 && keycore_entropy_capture_blocked());
	CHECK(expected.finish([](const uint8_t* data,std::size_t size){ return std::equal(data,data+size,digest.begin()); }));
	edge(false); step(); step(100); CHECK(keycore_entropy_capture_blocked()); resume(); CHECK(reports.size()==n);
	edge(true); CHECK(reports.back()==6); edge(false); CHECK(reports.back()==0);
	CHECK(keycore_entropy_capture_begin()); edge(true); CHECK(!keycore_entropy_capture_finish() && mixes==1); edge(false); resume();
	CHECK(keycore_entropy_capture_begin()); edge(true); pending=true; step(); pending=false; edge(false); resume(); CHECK(mixes==1);
	CHECK(keycore_entropy_capture_begin()); edge(true); mounted=false; tud_event_hook_cb(0,DCD_EVENT_BUS_RESET,true); step(); mounted=true; step(); CHECK(keycore_entropy_capture_blocked()); edge(false); resume(); CHECK(reports.back()==0 && mixes==1);
	CHECK(keycore_entropy_capture_begin()); keycore_entropy_capture_cancel(); resume(); CHECK(mixes==1);
}
int main(){ testCapture(); std::cout<<"Pico physical entropy integration tests PASS\n"; }
