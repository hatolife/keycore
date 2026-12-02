#include <pico/stdlib.h>
#include <tusb.h>
#include <debounce.hpp>
#include <keyboard_hid.hpp>
#include <mod_tap.hpp>
#include <layer_tap.hpp>
#include <feature.hpp>
#include <transaction_feature.hpp>
#ifdef KEYCORE_RESERVED_FLASH_PORT
#include "flash/reserved_port.hpp"
#include <startup_restore.hpp>
#endif
using namespace keycore;
extern "C" uint8_t ITF_HID_KB;
extern "C" bool is_busy(void);
extern "C" std::uint32_t keycore_usb_generation(void);
namespace {
// Pico 1用の試験ボード定義。各GPIOとGNDの間にスイッチを接続する。
constexpr unsigned pins[]={2,3,4};
constexpr unsigned configPin=5;
constexpr std::size_t count=sizeof(pins)/sizeof(pins[0]);
Action map[]={modTap(4,2),layerTap(5,1),key(6),transparent(),transparent(),key(7)};
Debounce debounce[count]{};
TapState states[count]{};
LayerMap layers(map,count,2);
Hid hid;
ReportQueue queue;
DynamicKeymap dynamic(map,count,2);
constexpr std::uint32_t boardId=0x5049434fu;
Configuration config(dynamic,boardId);
KeymapTransaction<count*2> transaction(dynamic,boardId,30000);
TransactionFeature<count*2> feature(config,transaction);
SettingGate gate;
std::uint32_t session=0, observedGeneration=0;
bool initialized=false, connected=false;
Action resolve(std::size_t i){ return layers.resolve(i); }
void emit(Action a,bool down){ layers.hold(a.layer,down); hid.apply(a,down); queue.push(hid.report()); }
TapHold<decltype(&resolve),decltype(&emit)> engine(states,count,175,resolve,emit);
bool online(){ return initialized && connected && tud_mounted() && !tud_suspended() && ITF_HID_KB!=0xff; }
bool idle(){
	if(is_busy() || queue.front() || !(hid.report()==Report{})){ return false; }
	for(std::size_t i=0;i<count;++i){ if(!gpio_get(pins[i]) || states[i].down || debounce[i].stable){ return false; } }
	return true;
}
void disconnect(){ connected=false; gate.reset(); feature.reset(); }
void syncUsbSession(){ const auto current=keycore_usb_generation(); if(current!=observedGeneration){ observedGeneration=current; disconnect(); } }
// タスクとHIDコールバックで同じ物理許可を検査する。
bool allowed(std::uint32_t now){ const bool pressed=!gpio_get(configPin); gate.sample(pressed,now); return gate.allowed(pressed); }
}
#ifdef KEYCORE_RESERVED_FLASH_PORT
// 上流mainの読取り専用区間からだけ呼ぶ。
extern "C" bool keycore_restore_at_boot(void){
	if(initialized || get_core_num()!=0){ return false; }
	static StartupRestore<count*2> restore;
	Rp2040FlashPort port;
	return restore.restore(dynamic,boardId,port);
}
#endif
extern "C" void keycore_keyboard_task(void){
	syncUsbSession();
	if(!initialized){ for(auto pin:pins){ gpio_init(pin); gpio_set_dir(pin,GPIO_IN); gpio_pull_up(pin); } gpio_init(configPin); gpio_set_dir(configPin,GPIO_IN); gpio_pull_up(configPin); initialized=true; }
	const auto now=to_ms_since_boot(get_absolute_time());
	for(std::size_t i=0;i<count;++i){ if(debounce[i].update(!gpio_get(pins[i]),now,5)){ engine.event({i,debounce[i].stable,now}); } }
	engine.tick(now);
	if(!tud_mounted() || tud_suspended() || ITF_HID_KB==0xff){ disconnect(); return; }
	if(!connected){ queue.resync(); connected=true; ++session; gate.reset(); feature.reset(); }
	feature.tick(session,now,allowed(now),idle());
	const auto* r=queue.front();
	if(r && tud_hid_n_ready(ITF_HID_KB) && tud_hid_n_keyboard_report(ITF_HID_KB,0,r->mods,r->keys.data())){ queue.pop(); }
}
// 設定用HIDのFeature Reportだけから呼び出す。認証用インターフェースとは共有しない。
extern "C" void keycore_config_set(const uint8_t* data,uint16_t size){
	syncUsbSession();
	if(!online()){ disconnect(); return; }
	const auto now=to_ms_since_boot(get_absolute_time());
	feature.set(data,size,session,now,allowed(now),idle());
	syncUsbSession();
}
extern "C" uint16_t keycore_config_get(uint8_t* data,uint16_t size){
	syncUsbSession();
	if(!online()){ disconnect(); return 0; }
	const auto now=to_ms_since_boot(get_absolute_time());
	feature.tick(session,now,allowed(now),idle());
	return static_cast<uint16_t>(feature.get(data,size));
}
