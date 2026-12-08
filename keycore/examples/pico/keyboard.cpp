#include <pico/stdlib.h>
#include "config_pin.hpp"
#include <tusb.h>
#include <debounce.hpp>
#include <keyboard_hid.hpp>
#include <mod_tap.hpp>
#include <layer_tap.hpp>
#include <feature.hpp>
#include <transaction_feature.hpp>
#ifdef KEYCORE_PICO_FIDO_LOCAL_PRESENCE
#include "physical_presence_bridge.h"
#include "local_presence_key_capture.hpp"
#if defined(KEYCORE_ENTROPY_EXPERIMENTAL_ROSC) || defined(KEYCORE_USB_SAVE_PREVIEW) || defined(KEYCORE_RESERVED_FLASH_PORT) || defined(KEYCORE_MANAGER_NCM_PREVIEW)
#error Pico local presence requires isolated read-only configuration
#endif
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
#include "entropy/timing_entropy.hpp"
#include "entropy/capture_mode.hpp"
#include "entropy/rng_service.h"
#include "entropy/capture_control.h"
extern "C" bool is_req_button_pending(void);
#endif
#ifdef KEYCORE_RESERVED_FLASH_PORT
#include "flash/reserved_port.hpp"
#include <startup_restore.hpp>
#endif
#ifdef KEYCORE_USB_SAVE_PREVIEW
#include "flash/reserved_port.h"
#include "usb_save_hooks.h"
#include <hardware/sync.h>
#include <save_feature.hpp>
#include <save_hid_completion.hpp>
extern "C" uint8_t ITF_CONFIG;
#endif
#ifdef KEYCORE_USB_SAVE_WRITE
#ifndef KEYCORE_USB_SAVE_PREVIEW
#error KEYCORE_USB_SAVE_WRITE requires KEYCORE_USB_SAVE_PREVIEW
#endif
#include "flash/reserved_port.hpp"
#include <reserved_keymap_store.hpp>
#include <hardware/structs/usb.h>
#include <hardware/regs/usb.h>
#endif
using namespace keycore;
extern "C" uint8_t ITF_HID_KB;
extern "C" bool is_busy(void);
extern "C" std::uint32_t keycore_usb_generation(void);
namespace {
// Pico 1用の試験ボード定義。各GPIOとGNDの間にスイッチを接続する。
constexpr unsigned pins[]={2,3,4};
constexpr unsigned configPin=PicoConfigPin;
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
#ifdef KEYCORE_USB_SAVE_PREVIEW
struct InterruptLock {
	const std::uint32_t state=save_and_disable_interrupts();
	~InterruptLock(){ restore_interrupts(state); }
};
#ifdef KEYCORE_USB_SAVE_WRITE
std::uint32_t writeToken=0;
bool writeCheck();
// 書込みは明示実験構成だけで有効にし、共有排他取得後と各物理操作直前に検査する。
struct SaveStore {
	Rp2040FlashPort port;
	ReservedKeymapStore<count*2,Rp2040FlashPort> store{port,boardId};
	StoreResult save(const DynamicKeymap& map,bool allowed,bool idle){
		return store.saveChecked(map,allowed,idle,[]{
			const auto irq=save_and_disable_interrupts(); const bool ok=writeCheck(); restore_interrupts(irq);
			if(!ok){ return StoreResult::Denied; }
			if(!keycore_flash_arm_write(writeCheck)){ return StoreResult::StorageError; }
			return StoreResult::Ok;
		});
	}
};
#else
// 実機Flashを変更しない接続試作。保存成功を返さない。
struct SaveStore {
	StoreResult save(const DynamicKeymap&,bool,bool){ return StoreResult::StorageError; }
};
#endif
struct UsbCompletion {
	bool response(std::uint8_t interfaceNumber,const std::uint8_t* data,std::size_t size,std::uint32_t board,std::uint32_t token){ return keycore_usb_save_response(interfaceNumber,data,size,board,token); }
	bool consume(std::uint32_t board,std::uint32_t token){ return keycore_usb_save_consume(board,token); }
	bool permitted(std::uint32_t board,std::uint32_t token){ return keycore_usb_save_permitted(board,token); }
	void revoke(){ keycore_usb_save_revoke(); }
};
SaveStore store;
UsbCompletion completion;
DeferredSave<count*2,SaveStore> save(dynamic,store,boardId,30000);
SaveFeature<count*2,SaveStore> saveFeature(config,transaction,save,boardId);
SaveHidCompletion<decltype(saveFeature),UsbCompletion> feature(saveFeature,completion,boardId);
#else
TransactionFeature<count*2> feature(config,transaction);
#endif
SettingGate gate;
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
TimingEntropy timingEntropy;
EntropyCaptureMode<TimingEntropy> entropyCapture(timingEntropy);
std::uint64_t lastEntropyScan=0;
#endif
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
#ifdef KEYCORE_PICO_FIDO_LOCAL_PRESENCE
// GPIOを承認要求ごとに直接読み、論理キーマップやUSB入力を証拠にしない。
constexpr std::size_t presenceKey=2;
LocalPresenceKeyCapture presenceCapture;
PresenceInput readLocalPresence(){
	std::uint64_t pressed=0;
	for(std::size_t i=0;i<count;++i){ if(!gpio_get(pins[i])){ pressed|=std::uint64_t{1}<<i; } }
	return {pressed,false,online() && keycore_usb_generation()==observedGeneration,transaction.active() || !gpio_get(configPin)};
}
#endif
void disconnect(){
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	entropyCapture.cancel();
#endif
	connected=false; gate.reset(); feature.reset();
}
void syncUsbSession(){ const auto current=keycore_usb_generation(); if(current!=observedGeneration){ observedGeneration=current; disconnect(); } }
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
// 認証要求・設定許可・設定トランザクションと収集操作を兼用しない。
bool entropyEligible(){ return online() && !is_busy() && !is_req_button_pending() && !transaction.active() && gpio_get(configPin); }
bool entropyReleased(){ for(std::size_t i=0;i<count;++i){ if(!gpio_get(pins[i]) || debounce[i].stable){ return false; } } return true; }
#endif
// タスクとHIDコールバックで同じ物理許可を検査する。
bool allowed(std::uint32_t now){
#ifdef KEYCORE_USB_SAVE_PREVIEW
	const bool pressed=!gpio_get(configPin); gate.sample(pressed,now); return gate.allowed(pressed);
#else
	// SET_REPORT実転送完了を検査しない通常版は読取り専用とする。
	(void)now;
	return false;
#endif
}
#ifdef KEYCORE_USB_SAVE_WRITE
// IRQ停止中の短い検査。USBタスク・共有キューのロック・Flash操作を呼ばない。
bool writeCheck(){
	if(!writeToken || !online() || keycore_usb_generation()!=observedGeneration || saveFeature.pendingReceipt(session)!=writeToken){ return false; }
	if(!keycore_usb_save_permitted(boardId,writeToken) || tud_task_event_ready() || !tud_hid_n_ready(ITF_HID_KB)){ return false; }
	const auto now=to_ms_since_boot(get_absolute_time());
	if(save.validate(session,now,gate.allowed(!gpio_get(configPin)),idle(),transaction.active())!=SaveState::Pending){ return false; }
	// CPU側のIRQが停止していてもUSBコントローラに到着済みのイベントを拒否する。SOFは除く。
	return !(usb_hw->ints & ~USB_INTS_DEV_SOF_BITS) && !(usb_hw->sie_status & (USB_SIE_STATUS_SETUP_REC_BITS | USB_SIE_STATUS_BUS_RESET_BITS | USB_SIE_STATUS_SUSPENDED_BITS)) && !usb_hw->buf_status;
}
#endif
void pollFeature(std::uint32_t now){
#ifdef KEYCORE_USB_SAVE_PREVIEW
	feature.poll(session,now,allowed(now),idle());
#else
	feature.tick(session,now,allowed(now),idle());
#endif
}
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
	if(!initialized){ for(auto pin:pins){ gpio_init(pin); gpio_set_dir(pin,GPIO_IN); gpio_pull_up(pin); } gpio_init(configPin); gpio_set_dir(configPin,GPIO_IN); gpio_pull_up(configPin); initialized=true;
#ifdef KEYCORE_PICO_FIDO_LOCAL_PRESENCE
		// GPIO4の新規長押しと解放を要求する。構成失敗時は承認を開始できない。
		configurePresence({{PresenceMode::Hold,std::uint64_t{1}<<presenceKey,1000},(std::uint64_t{1}<<count)-1,false,false,readLocalPresence});
#endif
	}
	const auto now=to_ms_since_boot(get_absolute_time());
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	if(entropyCapture.blocked()){
		if(!tud_mounted() || tud_suspended() || ITF_HID_KB==0xff){ disconnect(); }
		else if(!connected){ queue.resync(); connected=true; ++session; gate.reset(); feature.reset(); }
	}
	const auto entropyNow=time_us_64();
	const bool continuous=entropyNow>=lastEntropyScan && entropyNow-lastEntropyScan<=5000;
	lastEntropyScan=entropyNow;
	entropyCapture.poll(entropyNow,session,entropyEligible(),continuous && entropyReleased());
	if(entropyCapture.blocked()){
		for(std::size_t i=0;i<count;++i){ if(debounce[i].update(!gpio_get(pins[i]),now,5)){ entropyCapture.localEdge(time_us_64()); } }
		return;
	}
#endif
	for(std::size_t i=0;i<count;++i){
		if(!debounce[i].update(!gpio_get(pins[i]),now,5)){ continue; }
#ifdef KEYCORE_PICO_FIDO_LOCAL_PRESENCE
		if(i==presenceKey && !presenceCapture.forward(debounce[i].stable,presenceActive())){ continue; }
#endif
		engine.event({i,debounce[i].stable,now});
	}
	engine.tick(now);
	if(!tud_mounted() || tud_suspended() || ITF_HID_KB==0xff){ disconnect(); return; }
	if(!connected){ queue.resync(); connected=true; ++session; gate.reset(); feature.reset(); }
	pollFeature(now);
	const auto* r=queue.front();
	if(r && tud_hid_n_ready(ITF_HID_KB) && tud_hid_n_keyboard_report(ITF_HID_KB,0,r->mods,r->keys.data())){ queue.pop(); }
}
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
// 明示的な管理操作から同じcore0文脈で呼ぶ。通常のキー操作やCTAPからは開始しない。
extern "C" bool keycore_entropy_capture_begin(void){
	syncUsbSession();
	if(!entropyEligible() || !idle() || !tud_hid_n_ready(ITF_HID_KB) || keycore_rng_available()!=0){ return false; }
	gate.reset(); feature.reset();
	lastEntropyScan=time_us_64();
	return entropyCapture.begin(lastEntropyScan,session,true,true);
}
extern "C" bool keycore_entropy_capture_finish(void){
	syncUsbSession();
	return entropyCapture.finish(time_us_64(),session,entropyEligible(),[](const std::uint8_t* data,std::size_t size){ return keycore_rng_supplement(data,size)==0; });
}
extern "C" void keycore_entropy_capture_cancel(void){ entropyCapture.cancel(); }
extern "C" bool keycore_entropy_capture_blocked(void){ return entropyCapture.blocked(); }
#endif
// 設定用HIDのFeature Reportだけから呼び出す。認証用インターフェースとは共有しない。
extern "C" void keycore_config_set(const uint8_t* data,uint16_t size){
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	if(entropyCapture.blocked()){ feature.reset(); gate.reset(); return; }
#endif
#ifdef KEYCORE_USB_SAVE_PREVIEW
	InterruptLock lock;
	if(!keycore_usb_set_consume(ITF_CONFIG,size)){ feature.reset(); gate.reset(); return; }
#endif
	syncUsbSession();
	if(!online()){ disconnect(); return; }
	const auto now=to_ms_since_boot(get_absolute_time());
	feature.set(data,size,session,now,allowed(now),idle());
	syncUsbSession();
}
extern "C" uint16_t keycore_config_get(uint8_t* data,uint16_t size){
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	if(entropyCapture.blocked()){ return 0; }
#endif
	syncUsbSession();
	if(!online()){ disconnect(); return 0; }
	const auto now=to_ms_since_boot(get_absolute_time());
	pollFeature(now);
#ifdef KEYCORE_USB_SAVE_PREVIEW
	return static_cast<uint16_t>(feature.get(ITF_CONFIG,data,size,session));
#else
	return static_cast<uint16_t>(feature.get(data,size));
#endif
}
#ifdef KEYCORE_USB_SAVE_PREVIEW
// 上流core0_loopからだけ呼ぶ。execute_tasksやHIDコールバックからは呼ばない。
extern "C" void keycore_save_outer_task(void){
	static bool active=false;
	if(active){ return; }
	active=true;
	struct Reset { bool& value; ~Reset(){ value=false; } } reset{active};
	syncUsbSession();
	if(!online()){ disconnect(); return; }
	const auto now=to_ms_since_boot(get_absolute_time());
	const bool transportIdle=!tud_task_event_ready() && tud_hid_n_ready(ITF_HID_KB) && keycore_flash_peer_available();
	const auto token=saveFeature.pendingReceipt(session);
	if(!feature.take(session,now,allowed(now),idle(),transportIdle)){ return; }
	struct Revoke { ~Revoke(){ keycore_usb_save_revoke(); } } revoke;
	syncUsbSession();
	if(!online()){ disconnect(); return; }
	if(!keycore_usb_save_permitted(boardId,token) || tud_task_event_ready()){ return; }
#ifdef KEYCORE_USB_SAVE_WRITE
	writeToken=token;
	struct ClearToken { ~ClearToken(){ writeToken=0; } } clearToken;
#endif
	const auto current=to_ms_since_boot(get_absolute_time());
	saveFeature.tick(session,current,allowed(current),idle(),true);
}
#endif

#ifdef KEYCORE_MANAGER_NCM_PREVIEW
#include <keymap_image.hpp>
// 隔離読取り専用Managerに既存KCKMだけを提供する。設定HIDや書込み入口を追加しない。
extern "C" bool keycore_manager_preview_read_keymap(std::uint8_t* out,std::size_t capacity,std::size_t* written){
	if(!written){ return false; }
	*written=0; if(!initialized || !out){ return false; }
	const auto size=keymapImageSize(dynamic);
	if(!size || size>capacity || !saveKeymap(dynamic,boardId,out,size)){ return false; }
	*written=size; return true;
}
#endif
