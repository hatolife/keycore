#include <configuration.hpp>
#include <keymap_image.hpp>
#include "default_keymap.hpp"
#include <algorithm>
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
#ifdef SS44_APPROVAL_HOST_PREVIEW
extern "C" bool keycore_ss44_test_begin_approval(void);
static std::uint32_t localRaw=0;
bool gpio_get(unsigned p){
	for(std::size_t r=0;r<ss44::Rows;++r){
		if(!dir[ss44::RowPins[r]]){ continue; }
		for(std::size_t c=0;c<ss44::Cols;++c){ if(p==ss44::ColPins[c]){ return !(localRaw&(1u<<(r*ss44::Cols+c))); } }
	}
	return true;
}
#else
bool gpio_get(unsigned p){ return p!=8 || !pressed; }
#endif
void busy_wait_us_32(unsigned){}
std::uint32_t get_absolute_time(){ return now; }
bool tud_mounted(){ return true; }
bool tud_suspended(){ return false; }
bool tud_hid_n_ready(std::uint8_t){ return ready; }
#ifdef SS44_APPROVAL_HOST_PREVIEW
static unsigned nonemptyReports=0;
bool tud_hid_n_keyboard_report(std::uint8_t,std::uint8_t,std::uint8_t mods,const std::uint8_t* keys){
	if(mods || std::any_of(keys,keys+6,[](std::uint8_t k){ return k!=0; })){ ++nonemptyReports; }
	return true;
}
#else
bool tud_hid_n_keyboard_report(std::uint8_t,std::uint8_t,std::uint8_t,const std::uint8_t*){ return true; }
#endif
bool tud_task_event_ready(){ return queued; }
std::uint32_t save_and_disable_interrupts(){ auto prev=irq; irq=1; return prev; }
void restore_interrupts(std::uint32_t prev){ irq=prev; }
#ifdef KEYCORE_RESERVED_FLASH_PORT
#include <flash/reserved_port.h>
#include <storage_journal.hpp>
extern "C" bool keycore_restore_at_boot(void);
static unsigned core=0;
unsigned get_core_num(){ return core; }
static bool validLayout=true;
static std::array<std::uint8_t,8192> flash{};
extern "C" kc_flash_evidence_t keycore_flash_evidence(void){ return {validLayout?0x200000u:0u,0x10000000,0x100fe000,0x100fe000,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000}; }
extern "C" bool keycore_flash_read(size_t offset,uint8_t* out,size_t n){ CHECK(offset>=0xfe000 && offset<0x100000 && n<=0x100000-offset); std::copy_n(flash.begin()+offset-0xfe000,n,out); return true; }
struct BootFixture {
	bool read(unsigned slot,std::size_t offset,std::uint8_t* out,std::size_t n){ CHECK(slot<2 && offset+n<=4096); std::copy_n(flash.begin()+slot*4096+offset,n,out); return true; }
	bool erase(unsigned slot){ CHECK(slot<2); std::fill_n(flash.begin()+slot*4096,4096,0xff); return true; }
	bool program(unsigned slot,std::size_t offset,const std::uint8_t* in,std::size_t n){ CHECK(slot<2 && offset+n<=4096); std::copy_n(in,n,flash.begin()+slot*4096+offset); return true; }
};
void testBoot(){
	flash.fill(0xff); CHECK(!keycore_restore_at_boot());
	auto map=ss44::defaultKeymap(); map[0]=key(14); DynamicKeymap dynamic(map.data(),ss44::KeyCount,ss44::Layers);
	StorageJournal<16+4*ss44::KeyCount*ss44::Layers,256> journal; decltype(journal)::Payload image{}; BootFixture fixture;
	CHECK(saveKeymap(dynamic,0x5049434fu,image.data(),image.size()) && journal.save(fixture,image)); CHECK(!keycore_restore_at_boot());
	CHECK(saveKeymap(dynamic,ss44::BoardId,image.data(),image.size()) && journal.save(fixture,image));
	core=1; CHECK(!keycore_restore_at_boot()); core=0; validLayout=false; CHECK(!keycore_restore_at_boot()); validLayout=true;
	const auto before=flash; CHECK(keycore_restore_at_boot()); CHECK(flash==before);
}
#endif
#ifdef SS44_APPROVAL_HOST_PREVIEW
void testApproval(){
	ConfigPacket p{},r{};
	auto advance=[&](unsigned count){ while(count--){ ++now; keycore_keyboard_task(); } };
	auto send=[&](std::uint8_t op,std::uint8_t usage=0,bool proof=true){
		p={}; p[0]=1; p[1]=op; p[2]=9; p[8]=usage;
		uint32_t g=0,s=0; keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0x21,9,0x0300,3,16);
		if(proof){ keycore_usb_transfer_event(g,s,0,true,16); keycore_usb_transfer_event(g,s,0x80,true,0); }
		keycore_config_set(p.data(),p.size()); CHECK(!irq); return keycore_config_get(r.data(),r.size());
	};
	auto gesture=[&](){ localRaw=3; advance(180); localRaw=0; advance(120); };
	auto begin=[&](){ CHECK(keycore_ss44_test_begin_approval()); advance(100); };
	advance(100);
	CHECK(send(3,9)==16 && r[3]==4);
	const auto beforeNormal=nonemptyReports;
	gesture(); CHECK(nonemptyReports>beforeNormal && send(3,9)==16 && r[3]==4);
	// 待機開始前の押下では承認しない。
	localRaw=3; advance(100); begin(); advance(180);
	CHECK(send(1)==16 && r[8]==0);
	localRaw=0; advance(120);
	const auto beforeCapture=nonemptyReports;
	gesture();
	CHECK(nonemptyReports==beforeCapture && send(1)==16 && r[8]==1 && r[9]==1);
	CHECK(send(3,9)==16 && r[3]==0 && r[8]==9);
	CHECK(send(3,10,false)==0); CHECK(send(3,10)==16 && r[3]==4);
	begin(); gesture(); CHECK(send(1)==16 && r[8]==1);
	approval=true; advance(1); approval=false; CHECK(send(3,10)==16 && r[3]==4);
	begin(); localRaw=3; advance(100); ++generation; keycore_usb_save_invalidate(); advance(180); localRaw=0; advance(120);
	CHECK(send(3,10)==16 && r[3]==4);
	begin(); localRaw=3; advance(100); now+=10; advance(180); localRaw=0; advance(120);
	CHECK(send(3,10)==16 && r[3]==4);
	gesture(); CHECK(send(3,10)==16 && r[3]==0); CHECK(send(2)==16 && r[8]==10);
	busy=true; advance(1); busy=false; CHECK(send(3,11)==16 && r[3]==4);
	begin(); gesture(); remoteRaw=false; advance(10); CHECK(send(3,11)==16 && r[3]==5);
	remoteRaw=true; advance(100); CHECK(send(3,11)==16 && r[3]==0);
	CHECK(send(9)==16 && r[3]!=0);
}
#endif
void testRam(){
	ConfigPacket p{},r{};
	auto advance=[&](unsigned until){ while(now<until){ ++now; keycore_keyboard_task(); } };
	auto sendPacket=[&](const ConfigPacket& packet,bool proof=true,bool shortOut=false){
		uint32_t g=0,s=0; keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0x21,9,0x0300,3,16);
		if(proof){ keycore_usb_transfer_event(g,s,0,true,shortOut?15:16); keycore_usb_transfer_event(g,s,0x80,true,0); }
		keycore_config_set(packet.data(),packet.size()); CHECK(!irq); return keycore_config_get(r.data(),r.size());
	};
	auto send=[&](uint8_t op,uint8_t usage,bool proof=true,bool shortOut=false){ p={}; p[0]=1; p[1]=op; p[2]=9; p[8]=usage; return sendPacket(p,proof,shortOut); };
	advance(65); CHECK(send(2,0)==16 && r[3]==0); const auto initial=r[8]; CHECK(initial!=9);
#ifdef KEYCORE_RESERVED_FLASH_PORT
	CHECK(initial==14 && !keycore_restore_at_boot());
#endif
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
	// SS44全220アクションの実KCKMを使用し、一括適用の中断時は旧設定を保持する。
	auto keymap=ss44::defaultKeymap(); keymap[0]=key(12);
	DynamicKeymap imageMap(keymap.data(),ss44::KeyCount,ss44::Layers);
	std::array<std::uint8_t,16+4*ss44::KeyCount*ss44::Layers> image{};
	CHECK(saveKeymap(imageMap,ss44::BoardId,image.data(),image.size()));
	auto request=[](std::uint8_t op){ ConfigPacket packet{}; packet[0]=1; packet[1]=op; packet[2]=9; return packet; };
	auto begin=request(5); imageWrite32(begin.data()+4,ss44::BoardId); imageWrite32(begin.data()+8,static_cast<std::uint32_t>(image.size()));
	auto chunk=[&](std::size_t offset){ auto packet=request(6); imageWrite32(packet.data()+4,static_cast<std::uint32_t>(offset)); std::copy_n(image.data()+offset,std::min<std::size_t>(8,image.size()-offset),packet.data()+8); return packet; };
	auto commit=request(7);
	auto badBoard=begin; imageWrite32(badBoard.data()+4,0x5049434fu); CHECK(sendPacket(badBoard)==16 && r[3]==2);
	CHECK(sendPacket(begin)==16 && r[3]==0); CHECK(sendPacket(chunk(0))==16 && r[3]==0);
	CHECK(sendPacket(chunk(8),false)==0); CHECK(sendPacket(commit)==16 && r[3]==8); CHECK(send(2,0)==16 && r[8]==11);
	pressed=false; advance(353); pressed=true; advance(377);
	CHECK(sendPacket(begin)==16 && r[3]==0); CHECK(sendPacket(chunk(0))==16 && r[3]==0);
	pressed=false; advance(401); pressed=true; advance(425); CHECK(sendPacket(commit)==16 && r[3]==8); CHECK(send(2,0)==16 && r[8]==11);
	CHECK(sendPacket(begin)==16 && r[3]==0); CHECK(sendPacket(chunk(0))==16 && r[3]==0);
	remoteRaw=false; advance(437); remoteRaw=true; advance(449); CHECK(sendPacket(commit)==16 && r[3]==8); CHECK(send(2,0)==16 && r[8]==11);
	CHECK(sendPacket(begin)==16 && r[3]==0); CHECK(sendPacket(chunk(0))==16 && r[3]==0);
	++generation; keycore_usb_save_invalidate(); CHECK(sendPacket(commit)==0); advance(473); pressed=false; advance(497); pressed=true; advance(521); CHECK(sendPacket(commit)==16 && r[3]==8);
	CHECK(sendPacket(begin)==16 && r[3]==0); CHECK(send(3,13)==16 && r[3]==5);
	image.back()^=1; for(std::size_t offset=0;offset<image.size();offset+=8){ CHECK(sendPacket(chunk(offset))==16 && r[3]==0); } CHECK(sendPacket(commit)==16 && r[3]==2); CHECK(send(2,0)==16 && r[8]==11); image.back()^=1;
	CHECK(sendPacket(begin)==16 && r[3]==0);
	for(std::size_t offset=0;offset<image.size();offset+=8){ CHECK(sendPacket(chunk(offset))==16 && r[3]==0); }
	CHECK(sendPacket(commit)==16 && r[3]==0); CHECK(send(2,0)==16 && r[8]==12);
	compatible=false; CHECK(send(3,13)==16 && r[3]==4); compatible=true; pressed=false; advance(545); pressed=true; advance(569); CHECK(send(3,13)==16 && r[3]==4); CHECK(send(2,0)==16 && r[8]==12);
}
int main(){
#ifdef KEYCORE_RESERVED_FLASH_PORT
	testBoot();
#endif
#ifdef SS44_APPROVAL_HOST_PREVIEW
	testApproval(); std::cout<<"SS44 Master approval integration PASS\n";
#else
	testRam(); std::cout<<"SS44 guarded RAM configuration PASS\n";
#endif
}
