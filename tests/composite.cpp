#include <cstdlib>
#include <cstdint>
#include <array>
#include <vector>
#include <iostream>
#include "../keycore/auth/presence.h"
#include <keymap_image.hpp>
#include <algorithm>
#include <device/dcd.h>
extern "C" { std::uint32_t keycore_usb_generation(void); uint8_t ITF_HID_KB=1; void keycore_keyboard_task(void); void keycore_config_set(const uint8_t*,uint16_t); uint16_t keycore_config_get(uint8_t*,uint16_t); }
static std::uint32_t now=0;
static bool raw[6]={true,true,true,true,true,false}, mounted=true, ready=true, busy=false;
static std::vector<std::array<uint8_t,2>> reports;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void gpio_init(unsigned p){ CHECK(p>=2 && p<=5); }
void gpio_set_dir(unsigned,bool b){ CHECK(!b); }
void gpio_pull_up(unsigned){}
bool gpio_get(unsigned p){ return raw[p]; }
std::uint32_t get_absolute_time(){ return now; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return false; }
bool tud_hid_n_ready(uint8_t i){ CHECK(i==1); return ready; }
bool tud_hid_n_keyboard_report(uint8_t i,uint8_t id,uint8_t mods,const uint8_t* keys){ CHECK(i==1 && id==0); reports.push_back({mods,keys[0]}); return true; }
extern "C" bool is_busy(void){ return busy; }
void tick(unsigned t){ now=t; keycore_keyboard_task(); }
void testReadOnly(){
	using namespace keycore;
#if KEYCORE_PICO2_EVALUATION
	constexpr std::uint32_t expectedBoard=0x50494332u;
#else
	constexpr std::uint32_t expectedBoard=0x5049434fu;
#endif
	ConfigPacket req{},res{};
	auto send=[&](std::uint8_t op){ req[0]=1; req[1]=op; keycore_config_set(req.data(),req.size()); CHECK(keycore_config_get(res.data(),res.size())==res.size()); CHECK(keycore_config_get(res.data(),res.size())==0); req={}; return res[3]; };
	auto check=[&](){
		CHECK(send(1)==0 && res[4]==3 && res[6]==2 && res[8]==0);
		CHECK(send(4)==0 && imageRead32(res.data()+8)==expectedBoard);
		req[4]=2; CHECK(send(2)==0 && res[8]==6);
		req[4]=2; encodeAction(req.data()+8,key(9)); CHECK(send(3)==4);
		imageWrite32(req.data()+4,expectedBoard); imageWrite32(req.data()+8,40); CHECK(send(5)==4);
		CHECK(send(6)==8); CHECK(send(7)==8); CHECK(send(8)==0);
		CHECK(send(9)==3); CHECK(send(10)==3);
		req[4]=2; CHECK(send(2)==0 && res[8]==6);
	};
	check(); raw[5]=true; tick(60); tick(80); raw[5]=false; tick(81); tick(101); check();
	busy=true; check(); busy=false;
	raw[4]=false; tick(102); tick(107); CHECK(reports.back()[1]==6); check(); raw[4]=true; tick(108); tick(113);
	req[0]=1; req[1]=1; keycore_config_set(req.data(),req.size()); keycore_config_set(req.data(),15); CHECK(keycore_config_get(res.data(),res.size())==0); req={};
	const auto before=keycore_usb_generation(); tud_event_hook_cb(0,DCD_EVENT_SOF,true); CHECK(keycore_usb_generation()==before);
	req[0]=1; req[1]=1; keycore_config_set(req.data(),req.size()); tud_event_hook_cb(0,DCD_EVENT_BUS_RESET,true); CHECK(keycore_usb_generation()!=before); CHECK(keycore_config_get(res.data(),res.size())==0); req={};
	tick(114); check(); mounted=false; tick(115); mounted=true; tick(116); check();
	tud_mount_cb(); tick(117); check(); tud_event_hook_cb(0,DCD_EVENT_SUSPEND,true); tud_event_hook_cb(0,DCD_EVENT_RESUME,true); tick(118); check();
}
int main(){
	keycore_presence_t p{}; CHECK(!keycore_presence_step(&p,true,0)); CHECK(!keycore_presence_step(&p,true,100)); CHECK(!keycore_presence_step(&p,false,101)); CHECK(!keycore_presence_step(&p,false,121)); CHECK(!keycore_presence_step(&p,true,122)); CHECK(!keycore_presence_step(&p,true,142)); CHECK(!keycore_presence_step(&p,false,143)); CHECK(keycore_presence_step(&p,false,163));
	tick(0); CHECK(reports.size()==1 && reports.back()[1]==0); ready=false;
	raw[4]=false; tick(10); tick(15); raw[4]=true; tick(20); tick(25); CHECK(reports.size()==1);
	ready=true; tick(26); tick(27); CHECK(reports.size()==3 && reports[1][1]==6 && reports[2][1]==0);
	mounted=false; tick(30); raw[4]=false; tick(35); tick(40); raw[4]=true; tick(45); tick(50); mounted=true; tick(55); CHECK(reports.size()==4 && reports.back()[1]==0);
	testReadOnly();
	std::cout<<"composite read-only tests PASS\n";
}
