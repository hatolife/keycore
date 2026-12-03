#include <configuration.hpp>
#include <usb_save_hooks.h>
#include <hardware/gpio.h>
#include <hardware/structs/io_bank0.h>
#include <hardware/structs/pads_bank0.h>
#include <hardware/regs/pads_bank0.h>
#include <hardware/structs/usb.h>
#include <hardware/regs/usb.h>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
extern "C" { uint8_t ITF_HID_KB=1,ITF_CONFIG=3; void keycore_keyboard_task(); void keycore_config_set(const uint8_t*,uint16_t); uint16_t keycore_config_get(uint8_t*,uint16_t); }
static IoBank io; static PadsBank pads; static usb_hw_t usb;
IoBank* const io_bank0_hw=&io; PadsBank* const pads_bank0_hw=&pads; usb_hw_t* const usb_hw=&usb;
static bool dir[30]{}, pressed=false, busy=false, approval=false, ready=true, queued=false, compatible=true;
static std::uint32_t now=0,generation=1,irq=0;
bool remoteRaw=true;
extern "C" bool keycore_ss44_led_compatible(){ return compatible; }
extern "C" std::uint32_t keycore_usb_generation(){ return generation; }
extern "C" bool is_busy(){ return busy; }
extern "C" bool is_req_button_pending(){ return approval; }
void gpio_init(unsigned p){ CHECK(p<30); io.io[p].ctrl=GPIO_FUNC_SIO; dir[p]=false; pads.io[p]=PADS_BANK0_GPIO0_IE_BITS; }
void gpio_set_dir(unsigned p,bool value){ CHECK(p<30 && (p!=8 || !value)); dir[p]=value; }
void gpio_pull_up(unsigned p){ pads.io[p]|=PADS_BANK0_GPIO0_PUE_BITS; pads.io[p]&=~PADS_BANK0_GPIO0_PDE_BITS; }
void gpio_disable_pulls(unsigned p){ pads.io[p]&=~(PADS_BANK0_GPIO0_PUE_BITS|PADS_BANK0_GPIO0_PDE_BITS); }
void gpio_put(unsigned,bool){}
bool gpio_is_dir_out(unsigned p){ return dir[p]; }
bool gpio_get(unsigned p){ return p!=8 || !pressed; }
void busy_wait_us_32(unsigned){}
std::uint32_t get_absolute_time(){ return now; }
bool tud_mounted(){ return true; }
bool tud_suspended(){ return false; }
bool tud_hid_n_ready(std::uint8_t){ return ready; }
bool tud_hid_n_keyboard_report(std::uint8_t,std::uint8_t,std::uint8_t,const std::uint8_t*){ return true; }
bool tud_task_event_ready(){ return queued; }
std::uint32_t save_and_disable_interrupts(){ auto prev=irq; irq=1; return prev; }
void restore_interrupts(std::uint32_t prev){ irq=prev; }
void testRam(){
	ConfigPacket p{},r{};
	auto advance=[&](unsigned until){ while(now<until){ ++now; keycore_keyboard_task(); } };
	auto send=[&](uint8_t op,uint8_t usage,bool proof=true,bool shortOut=false){
		p={}; p[0]=1; p[1]=op; p[2]=9; p[8]=usage;
		uint32_t g=0,s=0; keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0x21,9,0x0300,3,16);
		if(proof){ keycore_usb_transfer_event(g,s,0,true,shortOut?15:16); keycore_usb_transfer_event(g,s,0x80,true,0); }
		keycore_config_set(p.data(),p.size()); CHECK(!irq); return keycore_config_get(r.data(),r.size());
	};
	advance(65); CHECK(send(2,0)==16 && r[3]==0); const auto initial=r[8]; CHECK(initial!=9);
	CHECK(send(3,9)==16 && r[3]==4); pressed=true; advance(89);
	CHECK(send(3,9,false)==0); CHECK(send(3,9)==16 && r[3]==4); CHECK(send(2,0)==16 && r[8]==initial);
	pressed=false; advance(113); pressed=true; advance(137); CHECK(send(1,0)==16 && r[8]==1 && r[9]==1);
	CHECK(send(3,9,true,true)==0); CHECK(send(2,0)==16 && r[8]==initial);
	pressed=false; advance(161); pressed=true; advance(185); CHECK(send(3,9)==16 && r[3]==0 && r[8]==9); CHECK(send(2,0)==16 && r[8]==9);
	usb.sie_status=USB_SIE_STATUS_SETUP_REC_BITS; CHECK(send(3,10)==16 && r[3]==5); usb.sie_status=0;
	queued=true; CHECK(send(3,10)==16 && r[3]==5); queued=false;
	ready=false; CHECK(send(3,10)==16 && r[3]==5); ready=true;
	remoteRaw=false; advance(197); CHECK(send(3,10)==16 && r[3]==5); remoteRaw=true; advance(209);
	approval=true; CHECK(send(3,10)==16 && r[3]==4); approval=false; CHECK(send(3,10)==16 && r[3]==4);
	pressed=false; advance(233); pressed=true; advance(257); CHECK(send(3,10)==16 && r[3]==0);
	++generation; keycore_usb_save_invalidate(); CHECK(send(3,11)==0); advance(281); CHECK(send(3,11)==16 && r[3]==4);
	pressed=false; advance(305); pressed=true; advance(329); CHECK(send(3,11)==16 && r[3]==0);
	compatible=false; CHECK(send(3,12)==16 && r[3]==4); compatible=true; pressed=false; advance(353); pressed=true; advance(377); CHECK(send(3,12)==16 && r[3]==4); CHECK(send(2,0)==16 && r[8]==11);
}
int main(){ testRam(); std::cout<<"SS44 guarded RAM configuration PASS\n"; }
