#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <keymap_image.hpp>
#include <usb_save_hooks.h>
#include <device/dcd.h>
#include "flash/reserved_port.h"
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
extern "C" { uint8_t ITF_HID_KB=1, ITF_CONFIG=3; void keycore_keyboard_task(void); void keycore_save_outer_task(void); void keycore_config_set(const uint8_t*,uint16_t); uint16_t keycore_config_get(uint8_t*,uint16_t); }
static std::uint32_t now=0;
static bool raw[6]={true,true,true,true,true,true}, mounted=true, ready=true, busy=false, peer=true, reenter=false, queued=false;
void gpio_init(unsigned){}
void gpio_set_dir(unsigned,bool){}
void gpio_pull_up(unsigned){}
bool gpio_get(unsigned p){ return raw[p]; }
std::uint32_t get_absolute_time(){ return now; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return false; }
bool tud_task_event_ready(){ return queued; }
bool tud_hid_n_ready(uint8_t i){ CHECK(i==1); return ready; }
bool tud_hid_n_keyboard_report(uint8_t,uint8_t,uint8_t,const uint8_t*){ return true; }
extern "C" bool is_busy(void){ return busy; }
extern "C" bool keycore_flash_peer_available(void){ if(reenter){ reenter=false; keycore_save_outer_task(); } return peer; }
void tick(unsigned t){ now=t; keycore_keyboard_task(); }
void testPreview(){
	constexpr std::uint32_t board=0x5049434fu;
	ConfigPacket p{},r{}; uint32_t g=0,s=0;
	auto send=[&](bool proof=true,bool shortOut=false){ keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0x21,9,0x0300,3,16); if(proof){ keycore_usb_transfer_event(g,s,0,true,shortOut?15:16); keycore_usb_transfer_event(g,s,0x80,true,0); } keycore_config_set(p.data(),p.size()); };
	auto set=[&](unsigned op,uint32_t token){ p={}; p[0]=1; p[1]=static_cast<uint8_t>(op); imageWrite32(p.data()+4,board); imageWrite32(p.data()+8,token); send(); };
	auto get=[&](){ keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0xa1,1,0x0300,3,16); CHECK(keycore_config_get(r.data(),r.size())==16 && r[3]==0); return r[12]; };
	auto finish=[&](){ keycore_usb_transfer_event(g,s,0x80,true,16); keycore_usb_transfer_event(g,s,0,true,0); };
	auto query=[&](uint32_t token){ set(10,token); return get(); };
	tick(0); tick(20); raw[5]=false; tick(21); tick(41);
	// 転送完了証拠がない要求と異常長の要求は受理しない。
	p={}; p[0]=1; p[1]=3; encodeAction(p.data()+8,key(9)); send(false); CHECK(keycore_config_get(r.data(),r.size())==0);
	send(true,true); CHECK(keycore_config_get(r.data(),r.size())==0);
	p={}; p[0]=1; p[1]=2; send(); CHECK(get()==0 && r[8]==4); finish();
	p={}; p[0]=1; p[1]=9; imageWrite32(p.data()+4,board); imageWrite32(p.data()+8,99); send(false); CHECK(keycore_config_get(r.data(),r.size())==0); keycore_save_outer_task();
	raw[5]=true; tick(42); tick(62); raw[5]=false; tick(63); tick(83);
	set(9,1); CHECK(get()==1); finish();
	// 新規予約専用要求の衝突ではPending応答を返さず、旧予約を進めない。
	p[12]=1; send(); keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0xa1,1,0x0300,3,16); CHECK(keycore_config_get(r.data(),r.size())==16 && r[3]==2); finish(); keycore_save_outer_task(); CHECK(query(1)==1); finish(); keycore_keyboard_task(); CHECK(query(1)==1); finish();
	peer=false; keycore_save_outer_task(); CHECK(query(1)==1); finish(); peer=true;
	ready=false; keycore_save_outer_task(); CHECK(query(1)==1); finish(); ready=true;
	queued=true; keycore_save_outer_task(); CHECK(query(1)==1); finish(); queued=false;
	reenter=true; keycore_save_outer_task(); CHECK(!reenter && query(1)==9); finish();
	set(9,2); CHECK(get()==1); finish(); raw[5]=true; keycore_save_outer_task(); CHECK(query(2)==4); finish();
	tick(84); tick(104); raw[5]=false; tick(105); tick(125);
	set(9,3); CHECK(get()==1); finish(); busy=true; keycore_save_outer_task(); busy=false; CHECK(query(3)==5); finish();
	set(9,4); CHECK(get()==1); finish(); keycore_usb_stamp_event(true,false,&g,&s); keycore_save_outer_task(); CHECK(query(4)==1); finish();
	keycore_usb_stamp_event(false,true,&g,&s); tud_event_hook_cb(0,DCD_EVENT_BUS_RESET,true); keycore_save_outer_task(); tick(126); set(10,4); CHECK(keycore_config_get(r.data(),r.size())==16 && r[3]==8);
}
void testGuardedRam(){
	constexpr std::uint32_t board=0x5049434fu;
	ConfigPacket p{},r{}; uint32_t g=0,s=0; unsigned sequence=0;
	auto request=[&](uint8_t op){ p={}; p[0]=1; p[1]=op; p[2]=static_cast<uint8_t>(++sequence); };
	auto send=[&](unsigned length=16,bool ack=true,unsigned interface=3){ keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0x21,9,0x0300,interface,16); keycore_usb_transfer_event(g,s,0,true,length); if(ack){ keycore_usb_transfer_event(g,s,0x80,true,0); } keycore_config_set(p.data(),p.size()); };
	auto get=[&](){ keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0xa1,1,0x0300,3,16); const auto n=keycore_config_get(r.data(),r.size()); keycore_usb_transfer_event(g,s,0x80,true,n); keycore_usb_transfer_event(g,s,0,true,0); return n; };
	auto exchange=[&](uint8_t status=0){ send(); CHECK(get()==16 && r[0]==1 && r[1]==p[1] && r[2]==p[2] && r[3]==status); };
	auto arm=[&](){ raw[5]=true; tick(now+1); tick(now+20); raw[5]=false; tick(now+1); tick(now+20); };
	auto readKey=[&](uint8_t index,uint8_t usage){ request(2); p[4]=index%3; p[6]=index/3; exchange(); CHECK(r[8]==usage); };
	auto setKey=[&](uint8_t usage){ request(3); encodeAction(p.data()+8,key(usage)); };
	arm(); setKey(9); exchange(); readKey(0,9);
	// 証拠のない再送・短い転送・ACK欠落・別インターフェースを拒否する。
	setKey(10); keycore_config_set(p.data(),p.size()); CHECK(get()==0); readKey(0,9);
	arm(); setKey(10); send(15); CHECK(get()==0); readKey(0,9);
	arm(); setKey(10); send(16,false); CHECK(get()==0); readKey(0,9);
	arm(); setKey(10); send(16,true,2); CHECK(get()==0); readKey(0,9);
	arm(); setKey(11); send(); keycore_config_set(p.data(),p.size()); CHECK(get()==0); readKey(0,11);
	// 完了した一括転送だけを適用し、USB世代変更時は途中データを破棄する。
	std::array<Action,6> actions{{key(4),key(5),key(6),key(7),key(8),key(9)}};
	DynamicKeymap map(actions.data(),3,2); std::array<uint8_t,40> image{}; CHECK(saveKeymap(map,board,image.data(),image.size()));
	auto begin=[&](){ request(5); imageWrite32(p.data()+4,board); imageWrite32(p.data()+8,image.size()); exchange(); };
	auto append=[&](unsigned offset){ request(6); imageWrite32(p.data()+4,offset); std::copy_n(image.data()+offset,8,p.data()+8); exchange(); };
	arm(); begin(); append(0); keycore_usb_stamp_event(false,true,&g,&s); tud_event_hook_cb(0,DCD_EVENT_BUS_RESET,true); tick(now+1); arm(); request(7); exchange(8); readKey(0,11);
	begin(); for(unsigned offset=0;offset<image.size();offset+=8){ append(offset); }
	request(7); exchange(); for(uint8_t i=0;i<6;++i){ readKey(i,actions[i].usage); }
}
int main(){ testPreview(); testGuardedRam(); std::cout<<"Pico save preview tests PASS\n"; }
