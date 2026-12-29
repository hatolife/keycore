#include "board_fixture.hpp"
#include <device/dcd.h>
#include <physical_presence_bridge.h>
#include <array>
#include <cassert>
#include <cstdio>
extern "C" {
std::uint8_t ITF_HID_KB=1;
bool keycore_fg16_setup();
void keycore_keyboard_task();
void verify_button(int);
std::uint16_t keycore_keyboard_get(std::uint8_t*,std::uint16_t);
void keycore_config_set(const std::uint8_t*,std::uint16_t);
std::uint16_t keycore_config_get(std::uint8_t*,std::uint16_t);
bool tud_hid_set_idle_cb(std::uint8_t,std::uint8_t);
void tud_hid_report_failed_cb(std::uint8_t,hid_report_type_t,const std::uint8_t*,std::uint16_t);
}
FakePio pio;
namespace {
std::uint32_t clockMs=0xfffffd00,start=0;
bool powered=false,mounted=false,suspended=false,target=false,other=false,ready=true;
unsigned row=99,initCount=0,scenario=0,presses=0,reports=0;
bool inRow(unsigned pin){ return pin==23 || pin==22 || pin==18 || pin==15; }
bool inCol(unsigned pin){ return pin==24 || pin==4 || pin==3 || pin==2 || pin==29 || pin==0; }
void tick(){
	++clockMs; keycore_keyboard_task();
	if(!pio.fifo[0].empty()){ pio.irq[0]=true; }
}
void run(unsigned n){ while(n--){ tick(); } }
std::uint8_t first(){
	std::array<std::uint8_t,8> r{};
	assert(keycore_keyboard_get(r.data(),7)==0 && keycore_keyboard_get(r.data(),8)==8 && !r[0] && !r[1]);
	return r[2];
}
void trial(unsigned test,int result){
	tud_mount_cb(); suspended=false; target=other=false;
	run(20);
	assert(first()==0);
	scenario=test; start=clockMs;
	verify_button(result);
	assert(!keycore::presenceActive() && keycore_presence_poll(false,clockMs)==2);
	if(!result){ assert(clockMs-start>=1100); }
	if(result==1){ assert(clockMs-start>=30000); }
	if(result==2 && test==3){ run(20); assert(first()==9); other=false; run(10); assert(!first()); }
	target=false; other=false; run(20);
}
}
void gpio_init(unsigned pin){ assert(pin==25 || pin==10 || inRow(pin) || inCol(pin)); ++initCount; }
void gpio_disable_pulls(unsigned pin){ assert(pin==25 || inRow(pin)); }
void gpio_set_dir(unsigned pin,bool out){
	if(pin==10){ assert(!out); return; }
	assert(inRow(pin));
	if(out){ assert(row==99); row=pin; }else{ assert(row==pin); row=99; }
}
void gpio_pull_up(unsigned pin){ assert(inCol(pin) || pin==10); }
void gpio_put(unsigned pin,bool value){ assert(inRow(pin) && !value); }
void gpio_set_input_enabled(unsigned pin,bool enable){ assert(inRow(pin) && !enable); }
bool gpio_get(unsigned pin){
	if(pin==25){ return powered; }
	if(pin==10){ return true; }
	assert(inCol(pin) && row!=99);
	if(pin==24 && row==15){ return !target; }
	if(pin==24 && row==23){ return !other; }
	return true;
}
void busy_wait_ms(unsigned n){ assert(n==20); clockMs+=n; }
void busy_wait_us_32(unsigned n){ assert(n==8 && row!=99); }
std::uint32_t time_us_32(){ return clockMs*1000; }
std::uint32_t get_absolute_time(){ return clockMs; }
extern "C" std::uint32_t board_millis(){ return clockMs; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return suspended; }
bool tud_disconnect(){ mounted=false; return true; }
bool tud_hid_n_ready(std::uint8_t i){ assert(i==1); return ready; }
bool tud_hid_n_keyboard_report(std::uint8_t i,std::uint8_t id,std::uint8_t mods,const std::uint8_t* keys){
	assert(i==1 && id==0 && !mods && ready);
	++reports;
	for(unsigned k=0;k<6;++k){
		if(keys[k]==47){ ++presses; assert(!keycore::presenceActive()); }
	}
	return true;
}
struct Stopped{};
[[noreturn]] void panic(const char*){ throw Stopped{}; }
extern "C" bool scan_board(){
	const auto elapsed=clockMs-start;
	target=elapsed>=35 && elapsed<1090;
	other=elapsed>=80 && elapsed<160;
	if(scenario==1){ target=elapsed<1100; }
	if(scenario==2){ target=elapsed>=35 && elapsed<1050; }
	if(scenario==4 && elapsed==1060){ tud_event_hook_cb(0,DCD_EVENT_BUS_RESET,true); }
	if(scenario==5 && elapsed==1060){ suspended=true; tud_suspend_cb(false); }
	if(scenario==6 && elapsed==100){ clockMs+=101; }
	tick();
	if(elapsed==100 && scenario!=6){ assert(first()==9); }
	return !(scenario==3 && elapsed==105);
}
int main(){
	// VBUS不在時はGPIO出力もFlash初期化も始めない。
	assert(!keycore_fg16_setup() && initCount==1 && !pio.programs);
	powered=true; pio.claimed[0]=true;
	assert(!keycore_fg16_setup() && !pio.programs);
	pio.claimed[0]=false;
	assert(keycore_fg16_setup() && !keycore_fg16_setup() && pio.programs==2);
	mounted=true; tud_mount_cb(); run(20);
	trial(0,0); trial(1,1); trial(2,1); trial(3,2); trial(4,2); trial(5,2); trial(6,2); trial(0,0);
	assert(presses==0);
	ready=false; target=true; run(10); assert(first()==47 && presses==0);
	ready=true; tick(); assert(presses==1);
	target=false; run(10); assert(!first());
	unsigned previous=reports;
	tud_hid_report_failed_cb(0,0,nullptr,0); tick(); assert(reports==previous);
	tud_hid_report_failed_cb(1,0,nullptr,0); tick(); assert(reports==previous+1);
	assert(tud_hid_set_idle_cb(1,2)); run(7); assert(reports==previous+1); tick(); assert(reports==previous+2);
	std::uint8_t data[16]={1,4};
	keycore_config_set(data,16);
	tud_event_hook_cb(0,DCD_EVENT_BUS_RESET,true); assert(!keycore_config_get(data,16)); run(20);
	keycore_config_set(data,16); assert(keycore_config_get(data,16)==16 && data[8]==0x36 && data[11]==0x46);
	powered=false;
	try { tick(); assert(false); }catch(const Stopped&){}
	assert(!mounted && !pio.programs && !pio.pinOutput && !keycore_presence_begin(clockMs,30000));
	std::puts("FG16 production-stage button_wait, GPIO, PIO and HID fixture PASS");
}
