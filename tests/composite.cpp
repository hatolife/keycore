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
void testBulk(){
	using namespace keycore;
	ConfigPacket req{},res{}; req[0]=1;
	auto send=[&](std::uint8_t op){ req[1]=op; ++req[2]; keycore_config_set(req.data(),req.size()); CHECK(keycore_config_get(res.data(),res.size())==res.size()); req.fill(0); req[0]=1; return res[3]; };
	Action map[6]={key(4),key(5),key(10),key(11),key(12),key(13)}; DynamicKeymap d(map,3,2); std::array<std::uint8_t,40> image{}; CHECK(saveKeymap(d,0x5049434fu,image.data(),image.size()));
	auto begin=[&](){ imageWrite32(req.data()+4,0x5049434fu); imageWrite32(req.data()+8,image.size()); return send(5); };
	auto upload=[&](){ CHECK(begin()==0); for(std::size_t i=0;i<image.size();i+=8){ imageWrite32(req.data()+4,i); std::copy_n(image.data()+i,8,req.data()+8); CHECK(send(6)==0); } };
	raw[5]=true; tick(160); tick(180); raw[5]=false; tick(181); tick(201);
	upload(); raw[5]=true; tick(202); CHECK(send(7)==8); req[4]=2; CHECK(send(2)==0 && res[8]==9);
	tick(222); raw[5]=false; tick(223); tick(243); upload(); busy=true; tick(244); busy=false; CHECK(send(7)==8);
	upload(); mounted=false; tick(245); mounted=true; tick(246); CHECK(send(7)==8); CHECK(begin()==4);
	raw[5]=true; tick(247); tick(267); raw[5]=false; tick(268); tick(288); upload(); CHECK(send(7)==0);
	req[4]=2; CHECK(send(2)==0 && res[8]==10);
	raw[4]=false; tick(289); tick(294); CHECK(reports.back()[1]==10); raw[4]=true; tick(295); tick(300);
}
void testUsbGeneration(){
	using namespace keycore;
	ConfigPacket req{},res{}; req[0]=1; req[1]=5; imageWrite32(req.data()+4,0x5049434fu); imageWrite32(req.data()+8,40);
	auto begin=[&](){ keycore_config_set(req.data(),req.size()); CHECK(keycore_config_get(res.data(),res.size())==res.size()); return res[3]; };
	CHECK(begin()==0); const auto before=keycore_usb_generation(); tud_event_hook_cb(0,DCD_EVENT_SOF,true); CHECK(keycore_usb_generation()==before);
	// mountedがtrueのままでもIRQのリセット通知が権限と保留中の設定を失効させる。
	tud_event_hook_cb(0,DCD_EVENT_BUS_RESET,true); CHECK(keycore_usb_generation()!=before); ConfigPacket commit{}; commit[0]=1; commit[1]=7; keycore_config_set(commit.data(),commit.size()); CHECK(keycore_config_get(res.data(),res.size())==0);
	tick(301); CHECK(begin()==4); raw[5]=true; tick(302); tick(322); raw[5]=false; tick(323); tick(343); CHECK(begin()==0);
	tud_mount_cb(); tick(344); CHECK(begin()==4); raw[5]=true; tick(345); tick(365); raw[5]=false; tick(366); tick(386); CHECK(begin()==0);
	tud_event_hook_cb(0,DCD_EVENT_SUSPEND,true); tud_event_hook_cb(0,DCD_EVENT_RESUME,true); tick(387); CHECK(begin()==4);
}
int main(){
	keycore_presence_t p{}; CHECK(!keycore_presence_step(&p,true,0)); CHECK(!keycore_presence_step(&p,true,100)); CHECK(!keycore_presence_step(&p,false,101)); CHECK(!keycore_presence_step(&p,false,121)); CHECK(!keycore_presence_step(&p,true,122)); CHECK(!keycore_presence_step(&p,true,142)); CHECK(!keycore_presence_step(&p,false,143)); CHECK(keycore_presence_step(&p,false,163));
	tick(0); CHECK(reports.size()==1 && reports.back()[1]==0); ready=false;
	raw[4]=false; tick(10); tick(15); raw[4]=true; tick(20); tick(25); CHECK(reports.size()==1);
	ready=true; tick(26); tick(27); CHECK(reports.size()==3 && reports[1][1]==6 && reports[2][1]==0);
	mounted=false; tick(30); raw[4]=false; tick(35); tick(40); raw[4]=true; tick(45); tick(50); mounted=true; tick(55); CHECK(reports.size()==4 && reports.back()[1]==0);
	using namespace keycore;
	ConfigPacket req{},res{}; req[0]=1; req[1]=3; write16(&req[4],2); encodeAction(&req[8],key(9));
	auto request=[&](){ keycore_config_set(req.data(),req.size()); CHECK(keycore_config_get(res.data(),res.size())==res.size()); CHECK(keycore_config_get(res.data(),res.size())==0); return res[3]; };
	CHECK(request()==4); raw[5]=true; tick(60); tick(80); raw[5]=false; tick(81); CHECK(request()==4); tick(101);
	busy=true; CHECK(request()==5); busy=false; CHECK(request()==0);
	raw[4]=false; CHECK(request()==5); tick(102); tick(107); CHECK(reports.back()[1]==9); raw[4]=true; tick(108); tick(113);
	keycore_config_set(req.data(),req.size()); keycore_config_set(req.data(),15); CHECK(keycore_config_get(res.data(),res.size())==0);
	mounted=false; tick(114); mounted=true; tick(115); CHECK(request()==4);
	raw[5]=true; tick(116); tick(136); raw[5]=false; tick(137); tick(157); CHECK(request()==0); raw[5]=true; CHECK(request()==4);
	testBulk();
	testUsbGeneration();
	std::cout<<"composite tests PASS\n";
}
