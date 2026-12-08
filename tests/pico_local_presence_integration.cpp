#include "physical_presence_bridge.h"
#include <device/dcd.h>
#include <array>
#include <cstdlib>
#include <iostream>
#include <vector>
extern "C" { uint8_t ITF_HID_KB=1; void keycore_keyboard_task(void); }
static std::uint32_t now=0;
static bool raw[6]={true,true,true,true,true,true}, mounted=true;
static std::vector<std::array<uint8_t,2>> reports;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void gpio_init(unsigned p){ CHECK(p>=2 && p<=5); }
void gpio_set_dir(unsigned,bool b){ CHECK(!b); }
void gpio_pull_up(unsigned){}
bool gpio_get(unsigned p){ return raw[p]; }
std::uint32_t get_absolute_time(){ return now; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return false; }
bool tud_hid_n_ready(uint8_t i){ CHECK(i==1); return true; }
bool tud_hid_n_keyboard_report(uint8_t i,uint8_t id,uint8_t mods,const uint8_t* keys){ CHECK(i==1 && id==0); reports.push_back({mods,keys[0]}); return true; }
extern "C" bool is_busy(void){ return false; }
void step(){ now+=5; keycore_keyboard_task(); }
void advance(unsigned steps){ for(unsigned i=0;i<steps;++i){ step(); } }
void waiting(unsigned steps){ for(unsigned i=0;i<steps;++i){ step(); CHECK(keycore_presence_poll(false,now)==0); } }
void normalKey(){ raw[4]=false; advance(2); CHECK(reports.back()[1]==6); raw[4]=true; advance(2); CHECK(reports.back()[1]==0); }
void testApproval(){
	CHECK(!keycore_presence_begin(now,5000));
	tud_mount_cb(); step(); CHECK(reports.size()==1 && reports.back()[1]==0);
	// 承認前に通常出力されたキーの解放を維持する。
	raw[4]=false; advance(2); CHECK(reports.back()[1]==6);
	CHECK(keycore_presence_begin(now,5000)); waiting(240); CHECK(reports.back()[1]==6);
	raw[4]=true; waiting(6); CHECK(reports.back()[1]==0);
	const auto n=reports.size();
	// 別の物理キーは認証待機中も通常入力できる。
	raw[2]=false; waiting(2); raw[2]=true; waiting(3); CHECK(reports.size()==n+2 && reports[n][1]==4 && reports.back()[1]==0);
	const auto before=reports.size();
	raw[4]=false; waiting(210); CHECK(reports.size()==before);
	raw[4]=true; waiting(4); step(); CHECK(keycore_presence_poll(false,now)==1);
	CHECK(keycore_presence_poll(false,now)==2); keycore_presence_end(); CHECK(reports.size()==before);
	normalKey();
}
void testCancel(){
	// 設定用GPIOを押している場合は承認を開始しない。
	raw[5]=false; CHECK(!keycore_presence_begin(now,5000)); raw[5]=true;
	CHECK(keycore_presence_begin(now,5000)); waiting(6);
	const auto n=reports.size(); raw[4]=false; waiting(8); CHECK(reports.size()==n);
	raw[5]=false; step(); CHECK(keycore_presence_poll(false,now)==2); keycore_presence_end(); raw[5]=true;
	raw[4]=true; advance(3); CHECK(reports.size()==n); normalKey();
	// 接続世代変更後も捕捉済みキーを通常出力へ戻さない。
	CHECK(keycore_presence_begin(now,5000)); waiting(6); raw[4]=false; waiting(8);
	mounted=false; tud_event_hook_cb(0,DCD_EVENT_BUS_RESET,true); step(); CHECK(keycore_presence_poll(false,now)==2); keycore_presence_end();
	mounted=true; step(); CHECK(reports.back()[1]==0); const auto resumed=reports.size();
	raw[4]=true; advance(3); CHECK(reports.size()==resumed); normalKey();
}
int main(){ testApproval(); testCancel(); std::cout<<"Pico local presence integration PASS\n"; }
