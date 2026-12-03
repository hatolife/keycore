#include "runtime.hpp"
#include "config_session.hpp"
#include "matrix_gpio.hpp"
#include "default_keymap.hpp"
#include <pico/rand.h>
#include <pio_half_duplex.hpp>
#include <bus.hpp>
#include <feature.hpp>
#include <tusb.h>
#ifdef SS44_RAM_CONFIG_PREVIEW
#ifndef SS44_SPLIT_RAW_EVIDENCE
#error SS44 RAM configuration requires split v2 evidence
#endif
#include "config_gpio_pico.hpp"
#ifdef SS44_APPROVAL_HOST_PREVIEW
#ifndef SS44_LOCAL_CAPTURE_PREVIEW
#error SS44 approval preview requires local capture
#endif
#include "config_approval_flow.hpp"
#endif
#include <transaction_feature.hpp>
#ifdef SS44_TAP_DANCE_PREVIEW
#include <dance_feature.hpp>
#endif
#include <usb_save_hooks.h>
#include <hardware/sync.h>
#include <hardware/structs/usb.h>
#include <hardware/regs/usb.h>
extern "C" uint8_t ITF_CONFIG;
extern "C" bool is_req_button_pending(void);
#endif
#ifdef KEYCORE_RESERVED_FLASH_PORT
#ifndef SS44_RAM_CONFIG_PREVIEW
#error SS44 restore requires guarded RAM configuration
#endif
#include <flash/reserved_port.hpp>
#include <startup_restore.hpp>
#endif
#if defined(SS44_TAP_DANCE_PREVIEW) && !defined(SS44_RAM_CONFIG_PREVIEW)
#error SS44 Tap Dance requires guarded RAM configuration
#endif
using namespace keycore;
using namespace ss44;
extern "C" uint8_t ITF_HID_KB;
extern "C" std::uint32_t keycore_usb_generation(void);
extern "C" bool is_busy(void);
namespace {
Keymap map=defaultKeymap();
Master master(map,300,24,60);
MatrixGpio gpio;
// PIO0は上流認証側のWS2812 LEDが使用するため、左右通信をPIO1に分離する。
PioHalfDuplex port(pio1,SplitPin,0,1);
DynamicKeymap dynamic(map.data(),KeyCount,Layers);
Configuration config(dynamic,BoardId);
#ifdef SS44_RAM_CONFIG_PREVIEW
KeymapTransaction<KeyCount*Layers> transaction(dynamic,BoardId,30000);
#ifdef SS44_TAP_DANCE_PREVIEW
DanceFeature<KeyCount*Layers,DanceCapacity,Master> feature(config,transaction,dynamic,master,BoardId,30000);
#else
TransactionFeature<KeyCount*Layers> feature(config,transaction);
#endif
#else
ConfigFeature feature(config);
#endif
ConfigSession session;
bool initialized=false, linkOk=false;
#ifdef SS44_RAM_CONFIG_PREVIEW
#ifdef SS44_APPROVAL_HOST_PREVIEW
// ホスト統合試験専用。保存を実行するポートを持たない。
struct DisabledSaveStore {
	bool stagedPending() const{ return false; }
	StagedStoreResult stagedState() const{ return StagedStoreResult::Idle; }
	void abortStagedSave(){}
};
DisabledSaveStore approvalStore;
ConfigApprovalFlow<Master,KeyCount*Layers,DisabledSaveStore> approvalFlow(master,dynamic,approvalStore,BoardId,{ConfigGestureKind::ChordHold,3u,100u,150u},0x3fffffu);
#else
ConfigGpioPort configPort;
ConfigGpio<ConfigGpioPort> configGpio(configPort);
ConfigPermission permission;
#endif
struct InterruptLock {
	const std::uint32_t state=save_and_disable_interrupts();
	~InterruptLock(){ restore_interrupts(state); }
};
bool authIdle(){ return !is_busy() && !is_req_button_pending(); }
#endif
#ifdef SS44_SPLIT_RAW_EVIDENCE
constexpr bool RequestRawEvidence=true;
#else
constexpr bool RequestRawEvidence=false;
#endif
#ifdef SS44_TAP_DANCE_PREVIEW
constexpr bool CancelReleased=true;
#else
constexpr bool CancelReleased=false;
#endif
auto& splitBus(){
	static SplitBusMaster<KeysPerSide,PioHalfDuplex> bus(port,KeysPerSide,12,2,8,24,60,get_rand_32(),RequestRawEvidence,CancelReleased);
	return bus;
}
// 入力停止候補を通知する。Flash保存許可そのものではない。
bool inputsIdle(std::uint32_t now){
	return linkOk && !is_busy() && tud_hid_n_ready(ITF_HID_KB) && master.inputsReleased(now,splitBus().remoteRawReleased(now));
}
bool available(){ return initialized && tud_mounted() && !tud_suspended() && ITF_HID_KB!=0xff; }
void resetFeature(){
	feature.reset();
#ifdef SS44_RAM_CONFIG_PREVIEW
#ifdef SS44_APPROVAL_HOST_PREVIEW
	approvalFlow.reset();
#else
	permission.reset();
#endif
#endif
}
bool syncSession(){ return session.sync(keycore_usb_generation(),available(),resetFeature); }
#ifdef SS44_RAM_CONFIG_PREVIEW
#ifdef SS44_APPROVAL_HOST_PREVIEW
// ホスト試験の固定Basic世代。USBや認証状態を毎回取得し、保存は許可しない。
ApprovedSaveEvidence approvalEvidence(std::uint32_t now){
	const bool eligible=syncSession() && authIdle();
	return {{keycore_usb_generation(),1,eligible},now,SaveReadiness::Cancel,transaction.active()};
}
bool samplePermission(std::uint32_t now){ return approvalFlow.mayEdit(approvalEvidence(now)); }
#else
bool samplePermission(std::uint32_t now){
	if(!syncSession() || !authIdle()){ permission.reset(); return false; }
	return permission.sample(keycore_usb_generation(),true,true,configGpio.sample(),now);
}
#endif
// IRQ未処理の新しい通信を検出する。SOF単独は設定変更を妨げない。
bool usbQuiet(){
	return !tud_task_event_ready() && !(usb_hw->ints & ~USB_INTS_DEV_SOF_BITS) && !(usb_hw->sie_status & (USB_SIE_STATUS_SETUP_REC_BITS | USB_SIE_STATUS_BUS_RESET_BITS | USB_SIE_STATUS_SUSPENDED_BITS)) && !usb_hw->buf_status;
}
#endif
}
#ifdef KEYCORE_RESERVED_FLASH_PORT
// 上流の起動時読取り区間からだけ復元する。設定Flashの書込み経路は接続しない。
extern "C" bool keycore_restore_at_boot(void){
	if(initialized || get_core_num()!=0){ return false; }
	static StartupRestore<KeyCount*Layers> restore;
	Rp2040FlashPort reader;
	return restore.restore(dynamic,BoardId,reader);
}
#endif
#ifdef SS44_APPROVAL_HOST_PREVIEW
// 信頼済み本体処理を模擬する試験専用入口。設定HIDには公開しない。
extern "C" bool keycore_ss44_test_begin_approval(void){
	InterruptLock lock;
	return approvalFlow.beginSession(approvalEvidence(to_ms_since_boot(get_absolute_time())));
}
#endif
extern "C" void keycore_keyboard_task(void){
	if(!initialized){ gpio.init(); linkOk=port.init(38400); initialized=true; }
	const auto now=to_ms_since_boot(get_absolute_time());
#ifdef SS44_APPROVAL_HOST_PREVIEW
	approvalFlow.beforeScan(approvalEvidence(now));
#endif
#ifdef SS44_TAP_DANCE_PREVIEW
	// 右側の切断取消を左側の新規押下より先に処理する。
	if(linkOk){ splitBus().step(now,[](Event e){ master.remote(e); }); }
	gpio.scan(master,now,50);
#else
	gpio.scan(master,now,50);
	if(linkOk){ splitBus().step(now,[](Event e){ master.remote(e); }); }
#endif
#ifdef SS44_APPROVAL_HOST_PREVIEW
	approvalFlow.afterScan(approvalEvidence(to_ms_since_boot(get_absolute_time())));
#endif
	master.tick(now);
	syncSession();
	if(!available()){ return; }
	auto& queue=master.reports();
	if(session.connect(available(),resetFeature)){ queue.resync(); }
	if(!syncSession()){ return; }
#ifdef SS44_RAM_CONFIG_PREVIEW
	const auto current=to_ms_since_boot(get_absolute_time());
	const bool allowed=samplePermission(current);
	feature.tick(keycore_usb_generation(),current,allowed,authIdle() && inputsIdle(current));
#endif
	const auto* r=queue.front();
	if(r && tud_hid_n_ready(ITF_HID_KB) && tud_hid_n_keyboard_report(ITF_HID_KB,0,r->mods,r->keys.data())){ queue.pop(); }
}
// 明示実験版だけ単一設定変更と一括RAM適用を許す。Flash保存は未接続。
extern "C" void keycore_config_set(const uint8_t* data,uint16_t size){
#ifdef SS44_RAM_CONFIG_PREVIEW
	InterruptLock lock;
	if(!keycore_usb_set_consume(ITF_CONFIG,size) || !syncSession()){ resetFeature(); return; }
	const auto now=to_ms_since_boot(get_absolute_time());
	const bool allowed=samplePermission(now);
	const bool idle=authIdle() && inputsIdle(now) && usbQuiet();
	feature.set(data,size,keycore_usb_generation(),now,allowed,idle);
#else
	if(!syncSession()){ return; }
	feature.set(data,size,false,inputsIdle(to_ms_since_boot(get_absolute_time())));
#endif
	syncSession();
}
extern "C" uint16_t keycore_config_get(uint8_t* data,uint16_t size){
	if(!syncSession()){ return 0; }
	const auto n=feature.get(data,size);
	if(!syncSession()){ return 0; }
	return static_cast<uint16_t>(n);
}
