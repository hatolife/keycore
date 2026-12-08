#include <configuration.hpp>
#include <keymap_image.hpp>
#include "default_keymap.hpp"
#ifdef SS44_TAP_DANCE_PREVIEW
#include <tap_dance_image.hpp>
#endif
#include <algorithm>
#include <usb_save_hooks.h>
#ifdef SS44_FIDO_LOCAL_PRESENCE
#include "fido_presence_policy.hpp"
extern "C" bool keycore_ss44_presence_notice(std::uint32_t,std::uint8_t*,std::uint8_t*);
#endif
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
static bool dir[30]{}, busy=false, approval=false, ready=true, queued=false, compatible=true;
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
static std::uint32_t localRaw=0;
bool gpio_get(unsigned p){
	for(std::size_t r=0;r<ss44::Rows;++r){
		if(!dir[ss44::RowPins[r]]){ continue; }
		for(std::size_t c=0;c<ss44::Cols;++c){ if(p==ss44::ColPins[c]){ return !(localRaw&(1u<<(r*ss44::Cols+c))); } }
	}
	return true;
}
void busy_wait_us_32(unsigned){}
std::uint32_t get_absolute_time(){ return now; }
bool tud_mounted(){ return true; }
bool tud_suspended(){ return false; }
bool tud_hid_n_ready(std::uint8_t){ return ready; }
static unsigned nonemptyReports=0;
bool tud_hid_n_keyboard_report(std::uint8_t,std::uint8_t,std::uint8_t mods,const std::uint8_t* keys){
	if(mods || std::any_of(keys,keys+6,[](std::uint8_t k){ return k!=0; })){ ++nonemptyReports; }
	return true;
}
bool tud_task_event_ready(){ return queued; }
std::uint32_t save_and_disable_interrupts(){ auto prev=irq; irq=1; return prev; }
void restore_interrupts(std::uint32_t prev){ irq=prev; }
#include <flash/reserved_port.h>
#include <storage_journal.hpp>
#ifdef SS44_HISTORY48_PREVIEW
#include <history_configuration_image.hpp>
#include <history_snapshot.hpp>
#endif
extern "C" bool keycore_restore_at_boot(void);
static unsigned core=0;
unsigned get_core_num(){ return core; }
static bool validLayout=true;
#ifdef SS44_HISTORY48_PREVIEW
constexpr std::size_t flashBase=0xf4000,writeEnd=0xfe000;
#else
constexpr std::size_t flashBase=0xfe000,writeEnd=0x100000;
#endif
static std::array<std::uint8_t,0x100000-flashBase> flash{};
extern "C" kc_flash_evidence_t keycore_flash_evidence(void){ return {validLayout?0x200000u:0u,0x10000000,0x10000000+flashBase,0x10000000+flashBase,0x10100000,0x10100000,0x10200000,0x10100000,0x10101000}; }
extern "C" bool keycore_flash_read(size_t offset,uint8_t* out,size_t n){ CHECK(offset>=flashBase && offset<0x100000 && n<=0x100000-offset); std::copy_n(flash.begin()+offset-flashBase,n,out); return true; }
struct BootFixture {
	bool read(unsigned slot,std::size_t offset,std::uint8_t* out,std::size_t n){ CHECK(slot<2 && offset+n<=4096); std::copy_n(flash.begin()+0xfe000-flashBase+slot*4096+offset,n,out); return true; }
	bool erase(unsigned slot){ CHECK(slot<2); std::fill_n(flash.begin()+0xfe000-flashBase+slot*4096,4096,0xff); return true; }
	bool program(unsigned slot,std::size_t offset,const std::uint8_t* in,std::size_t n){ CHECK(slot<2 && offset+n<=4096); std::copy_n(in,n,flash.begin()+0xfe000-flashBase+slot*4096+offset); return true; }
};
void testBoot(){
	flash.fill(0xff);
#ifndef SS44_HISTORY48_PREVIEW
	CHECK(!keycore_restore_at_boot());
#endif
	auto map=ss44::defaultKeymap(); map[0]=key(14); DynamicKeymap dynamic(map.data(),ss44::KeyCount,ss44::Layers);
	StorageJournal<16+4*ss44::KeyCount*ss44::Layers,256> journal; decltype(journal)::Payload image{}; BootFixture fixture;
	CHECK(saveKeymap(dynamic,0x5049434fu,image.data(),image.size()) && journal.save(fixture,image)); 
#ifndef SS44_HISTORY48_PREVIEW
	CHECK(!keycore_restore_at_boot());
#endif
	CHECK(saveKeymap(dynamic,ss44::BoardId,image.data(),image.size()) && journal.save(fixture,image));
	core=1; CHECK(!keycore_restore_at_boot()); core=0;
#ifndef SS44_HISTORY48_PREVIEW
	validLayout=false; CHECK(!keycore_restore_at_boot()); validLayout=true;
#endif
	const auto before=flash; CHECK(keycore_restore_at_boot()); CHECK(flash==before);
}
extern "C" void keycore_save_outer_task(void);
static bool leased=false,peer=true,injectUsb=false;
static bool (*writeGuard)(void)=nullptr;
static unsigned writes=0,guardChecks=0;
extern "C" bool keycore_flash_peer_available(void){ return peer; }
extern "C" kc_flash_enter_t keycore_flash_enter(void){ CHECK(!leased && !irq && core==0 && !writeGuard); if(!peer){ return KC_FLASH_BUSY; } leased=true; return KC_FLASH_ACQUIRED; }
extern "C" bool keycore_flash_leave(void){ CHECK(leased && !irq); leased=false; writeGuard=nullptr; return true; }
extern "C" bool keycore_flash_arm_write(bool (*check)(void)){ CHECK(leased && !writeGuard && check && !irq); writeGuard=check; return true; }
// CポートのIRQ停止中の最終判定を模擬する。
bool allowPhysicalWrite(){
	CHECK(leased && !irq && writeGuard && core==0);
	const auto check=writeGuard; writeGuard=nullptr;
	if(injectUsb){ injectUsb=false; uint32_t g=0,s=0; keycore_usb_stamp_event(true,false,&g,&s); }
	const auto previous=save_and_disable_interrupts(); ++guardChecks; const bool ok=check(); restore_interrupts(previous); return ok;
}
extern "C" bool keycore_flash_erase(size_t offset,size_t n){
	CHECK(offset>=flashBase && offset<writeEnd && offset%4096==0 && n==4096 && n<=writeEnd-offset);
	if(!allowPhysicalWrite()){ return false; }
	std::fill_n(flash.begin()+offset-flashBase,n,0xff); ++writes; now+=100; return true;
}
extern "C" bool keycore_flash_program(size_t offset,const uint8_t* in,size_t n){
	CHECK(offset>=flashBase && offset<writeEnd && n==256 && offset%256==0 && n<=writeEnd-offset && in);
	if(!allowPhysicalWrite()){ return false; }
	for(std::size_t i=0;i<n;++i){ CHECK(flash[offset-flashBase+i]==0xff); flash[offset-flashBase+i]=in[i]; }
	++writes; return true;
}
void testApprovalSave(){
	using namespace ss44;
	auto advance=[&](unsigned count){ while(count--){ ++now; keycore_keyboard_task(); CHECK(!irq && !leased); } };
	auto request=[&](std::uint8_t op,std::uint32_t token=0){
		ConfigPacket p{}; p[0]=1; p[1]=op; p[2]=9;
		if(op==9 || op==10){ imageWrite32(p.data()+4,BoardId); imageWrite32(p.data()+8,token); }
		return p;
	};
	auto exchange=[&](const ConfigPacket& p,bool complete=true){
		uint32_t g=0,s=0; keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0x21,9,0x0300,3,16);
		keycore_usb_transfer_event(g,s,0,true,16); keycore_usb_transfer_event(g,s,0x80,true,0);
		keycore_config_set(p.data(),p.size()); CHECK(!irq && !leased);
		keycore_usb_stamp_event(true,false,&g,&s); keycore_usb_setup_event(g,s,0xa1,1,0x0300,3,16);
		ConfigPacket r{}; CHECK(keycore_config_get(r.data(),r.size())==16 && !irq && !leased && r[1]==p[1]);
		keycore_usb_transfer_event(g,s,0x80,true,16); if(complete){ keycore_usb_transfer_event(g,s,0,true,0); } return r;
	};
	auto status=[&](std::uint8_t op,std::uint32_t token,std::uint8_t expected,bool complete=true){ const auto r=exchange(request(op,token),complete); if(r[3] || r[12]!=expected){ std::cerr<<"status token="<<token<<" op="<<unsigned(op)<<" got="<<unsigned(r[12])<<" err="<<unsigned(r[3])<<" expected="<<unsigned(expected)<<" now="<<now<<"\n"; } CHECK(!r[3] && imageRead32(r.data()+4)==BoardId && imageRead32(r.data()+8)==token && r[12]==expected); };
	auto step=[&](){ keycore_save_outer_task(); CHECK(!irq && !leased && !writeGuard); };
	auto gesture=[&](){ advance(150); localRaw=ConfigApprovalKeys; advance(3200); localRaw=0; advance(150); };
#ifdef SS44_HISTORY48_PREVIEW
	using Codec=HistoryConfigurationImage<16+4*KeyCount*Layers,32>;
	using Snapshot=HistorySnapshot<Codec::ImageBytes,10>;
	struct ReadBanks {
		bool read(unsigned slot,std::size_t offset,std::uint8_t* out,std::size_t n){ CHECK(slot<2 && offset+n<=20480); std::copy_n(flash.begin()+slot*20480+offset,n,out); return true; }
	};
	const auto legacy=flash;
	auto checkLegacy=[&](){ CHECK(std::equal(flash.begin()+0xfe000-flashBase,flash.end(),legacy.begin()+0xfe000-flashBase)); };
	auto readCurrent=[&](std::uint8_t usage,std::size_t histories,std::uint8_t danceUsage){
		Keymap map=defaultKeymap(); DynamicKeymap d(map.data(),KeyCount,Layers); Codec codec(d); Snapshot snapshot; Snapshot::Payload payload{}; StorageJournal<std::tuple_size<Snapshot::Payload>::value,256> j; ReadBanks bank;
		CHECK(j.load(bank,payload) && snapshot.decode(payload,BoardId,{Codec::ImageBytes,64,32,256,4096,40960},codec));
		CHECK(snapshot.count==histories+1); const auto& entry=snapshot.entries[0]; CHECK(entry.info.active); Codec::View v{}; CHECK(codec.view(BoardId,entry.image.data(),entry.image.size(),v) && loadKeymap(d,BoardId,v.keymap,v.keymapSize) && map[0].usage==usage);
		std::array<DanceEntry,32> dances{}; std::size_t count=0; CHECK(loadDanceImage(d,BoardId,v.dance,v.danceSize,dances.data(),dances.size(),count)); CHECK(count==1 && dances[0].binding.taps[0].usage==danceUsage); checkLegacy();
	};
	auto waitIdle=[&](){ for(unsigned i=0;i<20 && !exchange(request(1))[9];++i){ advance(1); } CHECK(exchange(request(1))[9]); };
	auto setDance=[&](std::uint8_t usage){
		Keymap map=defaultKeymap(); DynamicKeymap d(map.data(),KeyCount,Layers); DanceEntry binding{KeysPerSide,0,{{key(usage),{},{}},key(21),1}}; std::array<std::uint8_t,48> bytes{}; CHECK(saveDanceImage(d,BoardId,&binding,1,bytes.data(),bytes.size()));
		waitIdle(); auto p=request(13); imageWrite32(p.data()+4,BoardId); imageWrite32(p.data()+8,bytes.size()); CHECK(!exchange(p)[3]);
		for(std::size_t i=0;i<bytes.size();i+=8){ p=request(14); imageWrite32(p.data()+4,i); std::copy_n(bytes.data()+i,8,p.data()+8); CHECK(!exchange(p)[3]); } CHECK(!exchange(request(15))[3]);
	};
	auto save=[&](unsigned token,unsigned expected){
		waitIdle(); status(9,token,1); const auto before=writes; step(); CHECK(writes==before); gesture(); status(10,token,1,false); step(); CHECK(writes==before);
		for(unsigned i=0;i<150;++i){ advance(150); const auto r=exchange(request(10,token)); CHECK(!r[3]); if(r[12]!=1){ CHECK(r[12]==expected); CHECK(writes-before==(expected==2?85u:0u)); return; } const auto old=writes; step(); CHECK(writes-old<=1); step(); CHECK(writes-old<=1); checkLegacy(); }
		CHECK(false);
	};
	// 実HID経路からKCHIを一体適用し、承認・取消・読戻し・保存を検証する。
	Keymap desired=defaultKeymap(); desired[0]=key(9); DynamicKeymap desiredMap(desired.data(),KeyCount,Layers); Codec codec(desiredMap);
	Codec::Legacy keys{}; Codec::Image imported{}; std::array<std::uint8_t,48> dances{}; DanceEntry binding{KeysPerSide,0,{{key(20),{},{}},key(21),1}};
	CHECK(saveKeymap(desiredMap,BoardId,keys.data(),keys.size()) && saveDanceImage(desiredMap,BoardId,&binding,1,dances.data(),dances.size()) && codec.pack(BoardId,keys,dances.data(),dances.size(),imported));
	auto beginImport=[&](){ auto p=request(30); imageWrite32(p.data()+4,BoardId); imageWrite32(p.data()+8,imported.size()); return exchange(p)[3]; };
	auto stageImport=[&](const Codec::Image& image){
		waitIdle(); CHECK(!beginImport());
		for(std::size_t i=0;i<image.size();i+=8){ auto p=request(31); imageWrite32(p.data()+4,i); std::copy_n(image.data()+i,8,p.data()+8); CHECK(!exchange(p)[3]); }
	};
	auto readRam=[&](const Codec::Legacy& keyImage,const std::uint8_t* danceImage,std::size_t size){
		for(std::size_t l=0;l<Layers;++l){ for(std::size_t k=0;k<KeyCount;++k){ auto p=request(2); write16(p.data()+4,k); p[6]=l; const auto r=exchange(p); CHECK(!r[3] && std::equal(r.begin()+8,r.begin()+12,keyImage.begin()+12+4*(l*KeyCount+k))); } }
		const auto info=exchange(request(11)); CHECK(!info[3] && imageRead32(info.data()+4)==size);
		for(std::size_t i=0;i<size;i+=8){ auto p=request(12); imageWrite32(p.data()+4,i); const auto r=exchange(p); CHECK(!r[3] && std::equal(r.begin()+8,r.end(),danceImage+i)); }
	};
	advance(150); CHECK(exchange(request(2))[3]==4 && beginImport()==4); gesture(); gesture();
	auto oldMap=defaultKeymap(); oldMap[0]=key(14); DynamicKeymap oldDynamic(oldMap.data(),KeyCount,Layers); Codec::Legacy oldKeys{}; std::array<std::uint8_t,16> empty{};
	CHECK(saveKeymap(oldDynamic,BoardId,oldKeys.data(),oldKeys.size()) && saveDanceImage(oldDynamic,BoardId,nullptr,0,empty.data(),empty.size()));
	auto policy=request(19); policy[4]=1; const auto style=exchange(policy); CHECK(!style[3] && (style[15]==0 || style[15]==2));
	auto reserve=[&](){ auto p=request(23); p[4]=32; return exchange(p); };
	auto receipt=[&](std::uint8_t op,std::uint32_t token){ auto p=request(op); imageWrite32(p.data()+4,BoardId); imageWrite32(p.data()+8,token); return exchange(p); };
	stageImport(imported); CHECK(exchange(request(9,1))[3]==5 && exchange(request(13))[3]==5); CHECK(!exchange(request(33))[3]); readRam(oldKeys,empty.data(),empty.size());
	auto bad=imported; bad.back()=1; stageImport(bad);
	if(style[15]==2){ CHECK(reserve()[3]==7); CHECK(!exchange(request(33))[3]); }
	else{ CHECK(exchange(request(32))[3]==2); }
	readRam(oldKeys,empty.data(),empty.size());
	stageImport(imported);
	if(style[15]==2){
		CHECK(exchange(request(32))[3]==4); auto r=reserve(); CHECK(!r[3] && r[12]==1); auto token=imageRead32(r.data()+8); CHECK(token && receipt(24,token)[12]==1);
		CHECK(receipt(25,token)[3]==4); readRam(oldKeys,empty.data(),empty.size());
		stageImport(imported); r=reserve(); CHECK(!r[3] && r[12]==1); token=imageRead32(r.data()+8); CHECK(token && receipt(26,token)[12]==4); readRam(oldKeys,empty.data(),empty.size());
		stageImport(imported); r=reserve(); CHECK(!r[3] && r[12]==1); token=imageRead32(r.data()+8); const auto reports=nonemptyReports;
		gesture(); CHECK(nonemptyReports==reports); r=receipt(24,token); CHECK(!r[3] && r[12]==2); r=receipt(25,token); CHECK(!r[3] && r[12]==3 && receipt(25,token)[3]==7);
	}else{ CHECK(!exchange(request(32))[3] && exchange(request(32))[3]==8); }
	CHECK(!writes && flash==legacy); readRam(keys,dances.data(),dances.size()); save(1,2); readCurrent(9,1,20);
	if(style[15]==2){ return; }
	auto edit=request(3);
	const auto first=exchange(request(20)); CHECK(!first[3] && first[4]==3 && first[7]==1 && first[8]==1 && imageRead32(first.data()+12)==2);
	save(2,3); readCurrent(9,1,20);
	setDance(22); save(3,2); readCurrent(9,2,22);
	edit[8]=10; CHECK(!exchange(edit)[3]); waitIdle(); const auto beforeAbort=writes; status(9,4,1); gesture(); status(10,4,1); step();
	for(unsigned i=0;i<10 && writes==beforeAbort;++i){ advance(150); status(10,4,1); step(); }
	// 物理操作直前のUSB失効で新しい世代を確定させない。
	CHECK(writes==beforeAbort+1); const auto previous=writes; advance(150); status(10,4,1); injectUsb=true; step(); CHECK(!injectUsb && writes==previous); readCurrent(9,2,22);
	const auto failed=exchange(request(10,4)); CHECK(!failed[3] && failed[12]!=1 && failed[12]!=2);
	// 履歴の上限到達後に自動削除しない。確定画像と診断の世代を維持する。
	save(5,2); readCurrent(10,3,22);
	edit[8]=11; waitIdle(); CHECK(!exchange(edit)[3]); save(6,7); readCurrent(10,3,22);
	const auto full=exchange(request(20)); CHECK(!full[3] && full[7]==3 && full[8]==1 && imageRead32(full.data()+12)==4);
#else
	auto restore=[&](std::uint8_t expected){ Keymap map=defaultKeymap(); DynamicKeymap d(map.data(),KeyCount,Layers); StorageJournal<16+4*KeyCount*Layers,256> j; decltype(j)::Payload image{}; BootFixture b; CHECK(j.load(b,image) && loadKeymap(d,BoardId,image.data(),image.size()) && map[0].usage==expected); };
	advance(150); CHECK(exchange(request(2))[3]==4); status(9,1,4); step(); CHECK(!writes); restore(14);
	gesture(); CHECK(exchange(request(17))[5]==1); gesture(); CHECK(exchange(request(17))[6]==1);
	auto edit=request(3); edit[8]=9; CHECK(exchange(edit)[3]==0); status(9,2,1); CHECK(exchange(request(17))[5]==1);
	step(); CHECK(!writes); const auto reports=nonemptyReports; gesture(); CHECK(nonemptyReports==reports); status(10,2,1,false); step(); CHECK(!writes);
	status(10,2,1); peer=false; step(); CHECK(!writes); peer=true;
	core=1; step(); CHECK(!writes); core=0;
	step(); step(); CHECK(!writes); // 下位ジャーナルの開始だけを行う。
	status(10,2,1); step(); CHECK(writes==1 && guardChecks==1); restore(14);
	status(10,2,1); step(); CHECK(writes==1); // 消去で走査時刻が失効した。
	advance(150); status(10,2,1);
	for(unsigned i=0;i<5;++i){ if(i){ status(10,2,1); } step(); CHECK(writes==i+2 && guardChecks==writes); step(); CHECK(writes==i+2); }
	status(10,2,2); restore(9);
	// IRQ最終ガードの直前でUSB証拠を失効させ、旧確定データを保持する。
	edit[8]=10; CHECK(exchange(edit)[3]==0); status(9,3,1); gesture(); status(10,3,1); step();
	status(10,3,1); injectUsb=true; step(); CHECK(!injectUsb && writes==6 && guardChecks==7); restore(9);
	const auto failed=exchange(request(10,3)); CHECK(!failed[3] && failed[12]!=1 && failed[12]!=2);
	// 新規予約専用フラグでは過去の受付番号を再使用しない。
	auto fresh=request(9,3); fresh[12]=1; CHECK(exchange(fresh)[3]==2); step(); CHECK(writes==6);
	auto invalid=request(10,3); invalid[12]=1; CHECK(exchange(invalid)[3]==2);
	// 同一画像の明示保存でも承認を必要とし、確定済み画像には書き込まない。
	edit[8]=9; CHECK(exchange(edit)[3]==0);
	fresh=request(9,4); fresh[12]=1; CHECK(exchange(fresh)[12]==1); step(); CHECK(writes==6);
	gesture(); status(10,4,1); step(); status(10,4,3); CHECK(writes==6 && guardChecks==7); restore(9);
	CHECK(exchange(fresh)[3]==2); step(); CHECK(writes==6);
	// 承認後のローカル再押下と右側の明示的な非解放をそれぞれ取消しとして扱う。
	edit[8]=10; CHECK(exchange(edit)[3]==0); status(9,5,1); gesture(); status(10,5,1); step();
	localRaw=ConfigApprovalKeys; advance(1); localRaw=0; advance(150); const auto local=exchange(request(10,5)); CHECK(!local[3] && local[12]!=1 && local[12]!=2); step(); CHECK(writes==6);
	// 左右通信の応答待ち中は保存予約を開始しない。
	for(unsigned i=0;i<20 && !exchange(request(1))[9];++i){ advance(1); }
	CHECK(exchange(request(1))[9]); status(9,6,1); gesture(); status(10,6,1); step(); remoteRaw=false; advance(150); remoteRaw=true; advance(150);
	const auto remote=exchange(request(10,6)); CHECK(!remote[3] && remote[12]!=1 && remote[12]!=2); step(); CHECK(writes==6); restore(9);
#ifdef SS44_TAP_DANCE_PREVIEW
	// KCTDを含まない現行KCKM形式では、割当の消失につながる保存を拒否する。
	auto waitIdle=[&](){ for(unsigned i=0;i<20 && !exchange(request(1))[9];++i){ advance(1); } CHECK(exchange(request(1))[9]); };
	Keymap danceMap=defaultKeymap(); DynamicKeymap danceDynamic(danceMap.data(),KeyCount,Layers);
	DanceEntry binding{KeysPerSide,0,{{key(20),{},{}},key(21),1}};
	std::array<std::uint8_t,48> danceImage{}; CHECK(saveDanceImage(danceDynamic,BoardId,&binding,1,danceImage.data(),danceImage.size()));
	auto beginDance=[&](std::size_t size){ auto p=request(13); imageWrite32(p.data()+4,BoardId); imageWrite32(p.data()+8,static_cast<std::uint32_t>(size)); return p; };
	auto finishDance=[&](const auto& image){ for(std::size_t i=0;i<image.size();i+=8){ auto p=request(14); imageWrite32(p.data()+4,static_cast<std::uint32_t>(i)); std::copy_n(image.data()+i,8,p.data()+8); CHECK(exchange(p)[3]==0); } CHECK(exchange(request(15))[3]==0); };
	waitIdle(); CHECK(exchange(beginDance(danceImage.size()))[3]==0); CHECK(exchange(request(9,7))[3]==5); step(); CHECK(writes==6);
	finishDance(danceImage); const auto info=exchange(request(11)); CHECK(!info[3] && imageRead32(info.data()+4)==danceImage.size());
	for(std::size_t i=0;i<danceImage.size();i+=8){ auto p=request(12); imageWrite32(p.data()+4,static_cast<std::uint32_t>(i)); const auto r=exchange(p); CHECK(!r[3] && std::equal(r.begin()+8,r.end(),danceImage.begin()+i)); }
	status(9,7,4); step(); CHECK(writes==6); restore(9);
	std::array<std::uint8_t,16> emptyDance{}; CHECK(saveDanceImage(danceDynamic,BoardId,nullptr,0,emptyDance.data(),emptyDance.size()));
	waitIdle(); CHECK(exchange(beginDance(emptyDance.size()))[3]==0); finishDance(emptyDance);
	const auto emptyInfo=exchange(request(11)); CHECK(!emptyInfo[3] && imageRead32(emptyInfo.data()+4)==emptyDance.size());
	edit[8]=9; CHECK(exchange(edit)[3]==0); status(9,8,1); CHECK(exchange(beginDance(danceImage.size()))[3]==5);
	gesture(); status(10,8,1); step(); status(10,8,3); CHECK(writes==6); restore(9);
#endif
	CHECK(exchange(request(18))[3]==0); CHECK(exchange(request(2))[3]==4);
	++generation; keycore_usb_save_invalidate(); advance(150); CHECK(exchange(request(10,3))[3]==8); step(); CHECK(writes==6);
#endif
}
#ifdef SS44_FIDO_LOCAL_PRESENCE
void testFidoPresence(){
	using namespace ss44;
	const auto target=FidoPolicy.mode==PresenceMode::Any?1u:static_cast<std::uint32_t>(FidoPolicy.keys);
	const bool forward=FidoInput==FidoInputPolicy::Forward,conditional=FidoInput==FidoInputPolicy::SuppressOnSuccess;
	auto scan=[&](unsigned n){ while(n--){ ++now; keycore_keyboard_task(); CHECK(!irq && !leased); } };
	auto wait=[&](unsigned n){ while(n--){ scan(1); CHECK(keycore_presence_poll(false,now)==0); } };
	auto begin=[&](){ approval=true; CHECK(keycore_presence_begin(now,5000)); wait(30); };
	auto end=[&](){ keycore_presence_end(); approval=false; scan(120); };
	auto result=[&](){ int r=0; for(unsigned i=0;i<150 && !r;++i){ scan(1); r=keycore_presence_poll(false,now); } return r; };
	scan(150); CHECK(!presenceActive());
	// 要求前から押されているキーは新規承認にならない。
	localRaw=target; scan(100);
	if(forward){ approval=true; CHECK(keycore_presence_begin(now,5000)); wait(100); localRaw=0; wait(100); end(); }
	else{ CHECK(!keycore_presence_begin(now,5000)); localRaw=0; scan(150); }
	begin(); const auto before=nonemptyReports;
	std::uint8_t color=0,brightness=0; CHECK(keycore_ss44_presence_notice(now,&color,&brightness)==(FidoNotice!=FidoNoticeStyle::None));
	localRaw=target; wait(FidoPolicy.holdMs+100);
	if(!forward){ CHECK(nonemptyReports==before); }
	localRaw=0; CHECK(result()==1 && keycore_presence_poll(false,now)==2);
	keycore_presence_end_at(0,now); approval=false; scan(120);
	if(forward){ CHECK(nonemptyReports>before); }else{ CHECK(nonemptyReports==before); }
	if(FidoNotice==FidoNoticeStyle::None){ CHECK(!keycore_ss44_presence_notice(now,&color,&brightness)); }
	else{ CHECK(keycore_ss44_presence_notice(now,&color,&brightness) && color==(FidoNotice==FidoNoticeStyle::Mono?4:6) && brightness==4); }
	scan(1500); CHECK(!keycore_ss44_presence_notice(now,&color,&brightness));
	// 成立時抑止の未成立入力は通常HIDへ戻し、同じ要求で再承認しない。
	if(conditional){
		begin(); const auto n=nonemptyReports; localRaw=target&-target; wait(100); localRaw=0;
		CHECK(result()==2); end(); CHECK(nonemptyReports>n);
	}
	// 任意キー以外では別キーの通常入力を維持する。条件付き保留は別入力で失効する。
	if(FidoPolicy.mode!=PresenceMode::Any){
		const auto other=ConfigAllowedKeys&~(target|ConfigEntryKeys|ConfigApprovalKeys);
		if(other){ begin(); const auto n=nonemptyReports; localRaw=other&-other;
			if(conditional){ CHECK(result()==2); }else{ wait(100); }
			localRaw=0; scan(100); end(); CHECK(nonemptyReports>n);
		}
	}
	// USB世代失効と走査途絶で要求を失効させる。抑止した入力は再生しない。
	for(unsigned reason=0;reason<2;++reason){
		begin(); const auto n=nonemptyReports; localRaw=target; wait(100);
		if(reason==0){ ++generation; keycore_usb_save_invalidate(); }else{ now+=10; }
		scan(1); CHECK(keycore_presence_poll(false,now)==2); end(); localRaw=0; scan(150);
		if(!forward){ CHECK(nonemptyReports==n); }
	}
	CHECK(!presenceActive() && !writes);
}
#endif
int main(){
	testBoot();
#ifdef SS44_FIDO_LOCAL_PRESENCE
	testFidoPresence();
	std::cout<<"SS44 Master local presence integration PASS\n";
#else
	testApprovalSave();
	std::cout<<"SS44 Master approved save integration PASS\n";
#endif
}
