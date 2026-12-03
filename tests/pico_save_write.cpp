#include <cstdlib>
#include <iostream>
#include <keymap_store.hpp>
#include <usb_save_hooks.h>
#include <device/dcd.h>
#include <hardware/structs/usb.h>
#include <hardware/regs/usb.h>
#include "flash/reserved_port.h"
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
extern "C" { uint8_t ITF_HID_KB=1, ITF_CONFIG=3; void keycore_keyboard_task(void); void keycore_save_outer_task(void); void keycore_config_set(const uint8_t*,uint16_t); uint16_t keycore_config_get(uint8_t*,uint16_t); }
static std::uint32_t now=0;
static bool raw[6]={true,true,true,true,true,true}, locked=false, pendingAtEnter=false, pendingAfterErase=false, expireAtEnter=false;
static unsigned erases=0, programs=0;
static bool (*guard)(void)=nullptr;
static std::array<uint8_t,8192> flash{};
static usb_hw_t hardware;
usb_hw_t* const usb_hw=&hardware;
void gpio_init(unsigned){}
void gpio_set_dir(unsigned,bool){}
void gpio_pull_up(unsigned){}
bool gpio_get(unsigned p){ return raw[p]; }
std::uint32_t get_absolute_time(){ return now; }
bool tud_mounted(){ return true; }
bool tud_suspended(){ return false; }
bool tud_task_event_ready(){ return false; }
bool tud_hid_n_ready(uint8_t){ return true; }
bool tud_hid_n_keyboard_report(uint8_t,uint8_t,uint8_t,const uint8_t*){ return true; }
extern "C" bool is_busy(void){ return false; }
extern "C" bool keycore_flash_peer_available(void){ return true; }
extern "C" kc_flash_enter_t keycore_flash_enter(void){ CHECK(!locked); locked=true; guard=nullptr; if(pendingAtEnter){ hardware.sie_status=USB_SIE_STATUS_SETUP_REC_BITS; } if(expireAtEnter){ now+=30000; } return KC_FLASH_ACQUIRED; }
extern "C" bool keycore_flash_leave(void){ CHECK(locked); locked=false; guard=nullptr; return true; }
extern "C" bool keycore_flash_arm_write(bool (*check)(void)){ CHECK(locked && !guard && check); guard=check; return true; }
extern "C" kc_flash_evidence_t keycore_flash_evidence(void){ CHECK(locked); return {0x200000,0x10000000,0x100fe000,0x100fe000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000}; }
extern "C" bool keycore_flash_read(size_t offset,uint8_t* out,size_t size){ CHECK(locked && offset>=0xfe000 && size<=0x100000-offset); std::copy_n(flash.begin()+offset-0xfe000,size,out); return true; }
extern "C" bool keycore_flash_erase(size_t offset,size_t size){ CHECK(locked && guard && offset>=0xfe000 && size==4096); if(!guard()){ return false; } ++erases; std::fill_n(flash.begin()+offset-0xfe000,size,0xff); if(pendingAfterErase){ hardware.buf_status=1; } return true; }
extern "C" bool keycore_flash_program(size_t offset,const uint8_t* in,size_t size){ CHECK(locked && guard && offset>=0xfe000 && size==256); if(!guard()){ return false; } ++programs; for(size_t i=0;i<size;++i){ auto& b=flash[offset-0xfe000+i]; CHECK(b==0xff); b=in[i]; } return true; }
struct Reader { bool read(unsigned slot,std::size_t off,uint8_t* out,std::size_t n){ CHECK(slot<2 && off+n<=4096); std::copy_n(flash.begin()+slot*4096+off,n,out); return true; } };
void testWrite(){
	constexpr std::uint32_t board=0x5049434fu;
	flash.fill(0xff); ConfigPacket p{},r{}; uint32_t g=0,s=0;
	auto send=[&](bool proof=true,bool shortOut=false){ keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0x21,9,0x0300,3,16); if(proof){ keycore_usb_transfer_event(g,s,0,true,shortOut?15:16); keycore_usb_transfer_event(g,s,0x80,true,0); } keycore_config_set(p.data(),p.size()); };
	auto set=[&](unsigned op,uint32_t token){ p={}; p[0]=1; p[1]=static_cast<uint8_t>(op); imageWrite32(p.data()+4,board); imageWrite32(p.data()+8,token); send(); };
	auto get=[&](){ keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0xa1,1,0x0300,3,16); CHECK(keycore_config_get(r.data(),r.size())==16 && r[3]==0); return r[12]; };
	auto finish=[&](){ keycore_usb_transfer_event(g,s,0x80,true,16); keycore_usb_transfer_event(g,s,0,true,0); };
	auto query=[&](uint32_t token){ set(10,token); return get(); };
	auto request=[&](uint32_t token){ set(9,token); CHECK(get()==1); finish(); };
	auto tick=[&](uint32_t t){ now=t; keycore_keyboard_task(); };
	tick(0); tick(20); raw[5]=false; tick(21); tick(41);
	request(1); hardware.ints=USB_INTS_DEV_SOF_BITS; keycore_save_outer_task(); CHECK(query(1)==2 && erases==1 && programs==2); finish(); hardware.ints=0;
	request(2); keycore_save_outer_task(); CHECK(query(2)==3 && erases==1); finish();
	p={}; p[0]=1; p[1]=3; p[4]=2; encodeAction(p.data()+8,key(9)); send(); get(); finish();
	request(3); pendingAtEnter=true; keycore_save_outer_task(); pendingAtEnter=false; hardware.sie_status=0; CHECK(query(3)==4 && erases==1); finish();
	request(4); pendingAfterErase=true; keycore_save_outer_task(); pendingAfterErase=false; hardware.buf_status=0; CHECK(query(4)==9 && erases==2 && programs==2); finish();
	StorageJournal<40,256> journal; StorageJournal<40,256>::Payload image{}; Reader reader; CHECK(journal.load(reader,image)); Action a[6]{}; DynamicKeymap restored(a,3,2); CHECK(loadKeymap(restored,board,image.data(),image.size()) && a[2].usage==6);
	request(5); expireAtEnter=true; keycore_save_outer_task(); expireAtEnter=false; CHECK(query(5)==4 && erases==2); finish();
	request(6); keycore_save_outer_task(); CHECK(query(6)==2 && erases==3 && programs==4); finish(); CHECK(journal.load(reader,image) && loadKeymap(restored,board,image.data(),image.size()) && a[2].usage==9);
}
int main(){ testWrite(); std::cout<<"Pico save write tests PASS\n"; }
