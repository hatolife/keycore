#include "runtime.hpp"
#include "config_session.hpp"
#include "matrix_gpio.hpp"
#include "default_keymap.hpp"
#ifdef SS44_COMBO_MACRO_PREVIEW
#include "combo_macro_preview.hpp"
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
#include "one_shot_override_preview.hpp"
#endif
#include <pico/rand.h>
#include <pio_half_duplex.hpp>
#include <bus.hpp>
#include <feature.hpp>
#include <tusb.h>
#ifdef SS44_NKRO_PREVIEW
#include <algorithm>
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
#include "fido_presence_settings.hpp"
#include <physical_presence_bridge.h>
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
#ifndef SS44_SPLIT_RAW_EVIDENCE
#error SS44 entropy evaluation requires split v2 raw release evidence
#endif
#include "entropy/timing_entropy.hpp"
#include "entropy/capture_mode.hpp"
#include "entropy/rng_service.h"
#include "entropy/capture_control.h"
extern "C" bool is_req_button_pending(void);
#endif
#ifdef SS44_RAM_CONFIG_PREVIEW
#ifndef SS44_SPLIT_RAW_EVIDENCE
#error SS44 RAM configuration requires split v2 evidence
#endif
#include "config_gpio_pico.hpp"
#if defined(SS44_APPROVAL_HOST_PREVIEW) || defined(SS44_APPROVAL_SAVE_PREVIEW)
#ifndef SS44_LOCAL_CAPTURE_PREVIEW
#error SS44 approval preview requires local capture
#endif
#include "config_approval_flow.hpp"
#endif
#ifdef SS44_APPROVAL_SAVE_PREVIEW
#ifndef KEYCORE_RESERVED_FLASH_PORT
#error SS44 approval save requires reserved Flash
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
#error SS44 approval save and experimental entropy capture require separate builds
#endif
#include "approval_feature.hpp"
#include <flash/staged_reserved_port.hpp>
#include <reserved_keymap_store.hpp>
#ifdef SS44_HISTORY48_PREVIEW
#include "history_approval_store.hpp"
#ifdef SS44_COMPACT_HISTORY_PREVIEW
#include "history_compact_approval_store.hpp"
#include "history_complete_runtime.hpp"
#endif
#include <history_configuration_feature.hpp>
#include <flash/staged_history_port.hpp>
#ifdef SS44_MANAGER_NCM_PREVIEW
#include "manager_ncm.hpp"
#include <pico/unique_id.h>
extern "C" int random_fill_iterator(void*,unsigned char*,std::size_t);
#endif
#endif
#include <keycore/manager_access.hpp>
#include <keycore/config_notice.hpp>
#include "config_approval_policy.hpp"
#include "config_button_input.hpp"
#include "config_notice_settings.hpp"
#include "config_approval_settings.hpp"
#ifndef SS44_CONFIG_NOTICE_STYLE
#define SS44_CONFIG_NOTICE_STYLE 0
#endif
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
#if !defined(SS44_COMPACT_HISTORY_PREVIEW) && (defined(SS44_COMBO_MACRO_PREVIEW) || defined(SS44_ONE_SHOT_OVERRIDE_PREVIEW))
Master master(map,300,24,60,nullptr,175
#ifdef SS44_COMBO_MACRO_PREVIEW
	,&previewInputExtensions()
#endif
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
	,&previewInterpretExtensions()
#endif
);
#else
Master master(map,300,24,60);
#endif
MatrixGpio gpio;
// PIO0は上流認証側のWS2812 LEDが使用するため、左右通信をPIO1に分離する。
PioHalfDuplex port(pio1,SplitPin,0,1);
DynamicKeymap dynamic(map.data(),KeyCount,Layers);
#ifdef SS44_MANAGER_NCM_PREVIEW
// NCMと旧設定HIDの受信画像・トランザクションを二重に保持しない。
#ifdef SS44_COMPACT_HISTORY_PREVIEW
using ManagerRuntime=HistoryCompleteRuntime;
ManagerRuntime::Legacy importScratch{};
ManagerRuntime importRuntime(master,dynamic,importScratch,FidoCaptureMask);
#else
using ManagerRuntime=HistoryRuntime;
ManagerRuntime importRuntime(master,dynamic);
ManagerRuntime::Legacy importScratch{};
#endif
#else
Configuration config(dynamic,BoardId);
#ifdef SS44_RAM_CONFIG_PREVIEW
KeymapTransaction<KeyCount*Layers> transaction(dynamic,BoardId,30000);
#ifdef SS44_TAP_DANCE_PREVIEW
#ifdef SS44_HISTORY48_PREVIEW
DanceFeature<KeyCount*Layers,DanceCapacity,Master> danceFeature(config,transaction,dynamic,master,BoardId,30000);
HistoryRuntime importRuntime(master,dynamic);
HistoryRuntime::Legacy importScratch{};
HistoryConfigurationFeature<decltype(danceFeature),HistoryRuntime> feature(danceFeature,importRuntime,importScratch,BoardId,30000);
#else
DanceFeature<KeyCount*Layers,DanceCapacity,Master> feature(config,transaction,dynamic,master,BoardId,30000);
#endif
#else
TransactionFeature<KeyCount*Layers> feature(config,transaction);
#endif
#else
ConfigFeature feature(config);
#endif
#endif
ConfigSession session;
bool initialized=false, linkOk=false;
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
TimingEntropy timingEntropy;
EntropyCaptureMode<TimingEntropy> entropyCapture(timingEntropy);
void entropyEdge(){ entropyCapture.localEdge(time_us_64()); }
#endif
#ifdef SS44_RAM_CONFIG_PREVIEW
#ifdef SS44_APPROVAL_SAVE_PREVIEW
// 既定はRestricted。信頼済み左側の生物理操作でだけBasicへ移行する。
#ifdef SS44_MANAGER_NCM_PREVIEW
ManagerAccess managerAccess({true,false,false,ManagerTransport::Http});
#else
ManagerAccess managerAccess({true,false,false,ManagerTransport::ConfigHid});
#endif
ConfigNoticeSettings noticeSettings(static_cast<ConfigNoticeStyle>(SS44_CONFIG_NOTICE_STYLE));
#ifndef SS44_MANAGER_NCM_PREVIEW
bool applyApprovalSettings(const ConfigApprovalPolicy& policy);
bool acceptsApprovalSettings(const ConfigApprovalPolicy& policy);
#ifdef SS44_FIDO_LOCAL_PRESENCE
constexpr std::uint32_t ApprovalPolicyAllowed=ConfigSourceKeys;
bool applyFidoSettings(const FidoPresenceConfig& policy);
bool acceptsFidoSettings(const FidoPresenceConfig& policy);
FidoPresenceSettings fidoSettings(managerAccess,applyFidoSettings,acceptsFidoSettings);
#else
constexpr std::uint32_t ApprovalPolicyAllowed=ConfigSourceKeys;
#endif
ConfigButtonInput approvalButton(ConfigSourceGap);
#if SS44_CONFIG_APPROVAL_SOURCE == 1
ConfigGpioPort approvalGpioPort;
ConfigGpio<ConfigGpioPort> approvalGpio(approvalGpioPort);
#endif
ConfigApprovalSettings approvalSettings(managerAccess,{ConfigApprovalGesture,ConfigInitialWaitMs,ConfigSessionMs,ConfigSaveMs,ConfigInitialStyle},ApprovalPolicyAllowed,applyApprovalSettings,acceptsApprovalSettings);
ConfigGesture entryGesture(ConfigEntryGesture,ConfigAllowedKeys);
std::uint32_t writeToken=0;
bool releaseTracked=false,heldSaveReserved=false;
std::uint32_t releaseMask=0;
#endif
bool writeCheck();
#ifdef SS44_HISTORY48_PREVIEW
StagedRp2040History48Port approvalPort(writeCheck);
#ifdef SS44_COMPACT_HISTORY_PREVIEW
HistoryCompactApprovalStore<Master,StagedRp2040History48Port> approvalStore(master,dynamic,approvalPort,FidoCaptureMask);
#else
HistoryApprovalStore<Master,StagedRp2040History48Port> approvalStore(master,dynamic,approvalPort);
#endif
#ifndef SS44_MANAGER_NCM_PREVIEW
ConfigApprovalFlow<Master,KeyCount*Layers,decltype(approvalStore),DanceSaveTarget<DanceCapacity>> approvalFlow(master,dynamic,approvalStore,BoardId,ConfigApprovalGesture,ApprovalPolicyAllowed,ConfigInitialWaitMs,ConfigSessionMs,ConfigSaveMs,ConfigExternalApproval,ConfigSourceGap);
#endif
#else
StagedRp2040FlashPort approvalPort(writeCheck);
ReservedKeymapStore<KeyCount*Layers,StagedRp2040FlashPort> approvalStore(approvalPort,BoardId);
ConfigApprovalFlow<Master,KeyCount*Layers,decltype(approvalStore)> approvalFlow(master,dynamic,approvalStore,BoardId,ConfigApprovalGesture,ApprovalPolicyAllowed,ConfigInitialWaitMs,ConfigSessionMs,ConfigSaveMs,ConfigExternalApproval,ConfigSourceGap);
#endif
#ifndef SS44_MANAGER_NCM_PREVIEW
struct UsbCompletion {
	bool response(std::uint8_t interfaceNumber,const std::uint8_t* data,std::size_t size,std::uint32_t board,std::uint32_t token){ return keycore_usb_save_response(interfaceNumber,data,size,board,token); }
	bool consume(std::uint32_t board,std::uint32_t token){ return keycore_usb_save_consume(board,token); }
	void revoke(){ keycore_usb_save_revoke(); }
};
UsbCompletion completion;
#ifdef SS44_HISTORY48_PREVIEW
void historyDiagnostic(ConfigPacket& response){ approvalStore.diagnostic(response); }
std::uint8_t historyEntryDiagnostic(const ConfigPacket& request,ConfigPacket& response){ if(request[1]==21){ return approvalStore.entryDiagnostic(request,response); } return approvalStore.entryName(request,response); }
HistoryApplyEvidence historyApplyEvidence();
bool reserveHistoryCommand(const std::uint8_t* data,std::size_t size,std::uint32_t generation){ return approvalStore.queueHistoryCommand(data,size,generation,historyApplyEvidence); }
ApprovalFeature<decltype(feature),decltype(approvalFlow),UsbCompletion> approvalHid(feature,approvalFlow,completion,BoardId,ConfigEntryGesture,ConfigApprovalGesture,historyDiagnostic,historyEntryDiagnostic,ConfigApprovalSource,static_cast<std::uint8_t>(ConfigInitialStyle),reserveHistoryCommand);
#else
ApprovalFeature<decltype(feature),decltype(approvalFlow),UsbCompletion> approvalHid(feature,approvalFlow,completion,BoardId,ConfigEntryGesture,ConfigApprovalGesture,nullptr,nullptr,ConfigApprovalSource,static_cast<std::uint8_t>(ConfigInitialStyle));
#endif
#endif
#elif defined(SS44_APPROVAL_HOST_PREVIEW)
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
bool authIdle(){
#ifdef SS44_FIDO_LOCAL_PRESENCE
	if(presenceActive()){ return false; }
#endif
	return !is_busy() && !is_req_button_pending();
}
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
	return linkOk && !is_busy() && tud_hid_n_ready(ITF_HID_KB) && master.inputsReleased(now,splitBus().remoteRawReleased(now,master.inputDebounceMs()));
}
bool available(){ return initialized && tud_mounted() && !tud_suspended() && ITF_HID_KB!=0xff; }
#ifdef SS44_MANAGER_NCM_PREVIEW
void resetWeb();
#endif
void resetFeature(){
#ifdef SS44_ONE_SHOT_OVERRIDE_PREVIEW
	// USB世代失効・FIDO承認開始時に未消費の予約を破棄する。
	master.cancelOneShot();
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
	master.macroConnection(false);
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	entropyCapture.cancel();
#endif
#ifdef SS44_APPROVAL_SAVE_PREVIEW
#ifdef SS44_MANAGER_NCM_PREVIEW
	resetWeb();
#else
	approvalHid.reset(); approvalButton.reset(); heldSaveReserved=false;
	entryGesture.reset(); releaseTracked=false; releaseMask=0; writeToken=0;
	if(managerAccess.mode()!=ManagerMode::Restricted){ managerAccess.stop(); }
#endif
#else
	feature.reset();
#ifdef SS44_RAM_CONFIG_PREVIEW
#ifdef SS44_APPROVAL_HOST_PREVIEW
	approvalFlow.reset();
#else
	permission.reset();
#endif
#endif
#endif
}
bool syncSession(){ return session.sync(keycore_usb_generation(),available(),resetFeature); }
#ifdef SS44_FIDO_LOCAL_PRESENCE
FidoPresenceConfig fidoConfig(){
#if defined(SS44_APPROVAL_SAVE_PREVIEW) && !defined(SS44_MANAGER_NCM_PREVIEW)
	return fidoSettings.policy();
#else
	return {};
#endif
}
bool fidoSuppress(){ return fidoConfig().input==FidoInputPolicy::Suppress; }
bool fidoConditional(){ return fidoConfig().input==FidoInputPolicy::SuppressOnSuccess; }
bool fidoCaptureActive=false, fidoSampleValid=false, fidoScanFailed=false;
std::uint32_t fidoLastScan=0, fidoGeneration=0;
LocalPhysicalSample fidoSample;
void finishFidoCapture(bool replaySafe){
	if(fidoConditional() && fidoCaptureActive){ master.endConditionalPresence(presenceStatus()==PresenceEvent::Accepted,replaySafe && !fidoScanFailed); }
	master.requestLocalCapture(0); fidoCaptureActive=fidoSampleValid=fidoScanFailed=false; fidoGeneration=0;
}
PresenceInput readFidoPresence(){
	const auto now=to_ms_since_boot(get_absolute_time());
	bool writing=false;
#if defined(SS44_APPROVAL_SAVE_PREVIEW) && !defined(SS44_MANAGER_NCM_PREVIEW)
	writing=writeToken!=0;
#endif
	const bool online=session.matches(keycore_usb_generation(),available());
	if(!online || writing){ return {0,false,false,writing}; }
	if(!presenceActive()){
		// 前の要求と次の要求の間に走査が無い場合でも古い捕捉を再利用しない。
		finishFidoCapture(online && fidoGeneration==keycore_usb_generation());
		LocalPhysicalSample sample;
		if(!master.localPresenceSample(now,sample)){ return {}; }
		// 抑止版では通常出力中のキーを奪わない。要求の再試行で新規操作を行う。
		if((fidoSuppress() || fidoConditional()) && (sample.raw|sample.stable)){ return {}; }
		return {sample.raw|sample.stable,false,true,false};
	}
	if(!fidoCaptureActive || !fidoSampleValid || fidoScanFailed || now-fidoSample.now>5u){
		fidoScanFailed=true;
		if(fidoConditional()){ master.endConditionalPresence(false,false); }
		return {};
	}
	if(fidoConditional()){
		if(master.conditionalPresenceFailed()){ return {}; }
		const auto mask=master.conditionalPresenceSeen();
		return {(fidoSample.raw|fidoSample.stable)&mask,false,true,false};
	}
	return {fidoSample.raw|fidoSample.stable,false,true,false};
}
void beforeFidoScan(std::uint32_t now){
	const bool active=presenceActive();
	const auto generation=keycore_usb_generation();
	const bool online=session.matches(generation,available());
	if(!active){
		if(fidoCaptureActive){ finishFidoCapture(online && generation==fidoGeneration); }
		return;
	}
	if(!online || (fidoCaptureActive && generation!=fidoGeneration)){
		finishFidoCapture(false); fidoCaptureActive=true; fidoScanFailed=true; return;
	}
	if(!fidoCaptureActive){
		// 先行する設定予約と承認を破棄してから認証の入力を捕捉する。
		resetFeature(); fidoCaptureActive=true; fidoScanFailed=false; fidoGeneration=generation;
		if(fidoConditional()){ master.beginConditionalPresence(fidoConfig().mask()); }
	}else if(now-fidoLastScan>5u){
		fidoScanFailed=true;
		if(fidoConditional()){ master.endConditionalPresence(false,false); }
	}
	fidoSampleValid=false; fidoLastScan=now;
	if(fidoSuppress()){ master.requestLocalCapture(fidoConfig().mask()); }
	if(fidoConditional()){ master.phaseConditionalPresence(presenceGestureArmed(),presenceGestureComplete()); }
}
void afterFidoScan(std::uint32_t now){
	if(!fidoCaptureActive || !presenceActive() || fidoScanFailed){ return; }
	if(fidoSuppress()){ fidoSampleValid=master.takeLocalPhysical(now,fidoSample); }
	else{ fidoSampleValid=master.localPresenceSample(now,fidoSample); }
	if(!fidoSampleValid){
		fidoScanFailed=true;
		if(fidoConditional()){ master.endConditionalPresence(false,false); }
	}
}
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
// 右側の証拠は出力再開にのみ使用し、補助乱数には混合しない。
bool entropyEligible(){ return syncSession() && linkOk && !is_busy() && !is_req_button_pending(); }
#endif
#ifdef SS44_RAM_CONFIG_PREVIEW
#ifdef SS44_APPROVAL_SAVE_PREVIEW
bool usbQuiet();
#ifndef SS44_MANAGER_NCM_PREVIEW
bool transactionActive(){
#ifdef SS44_TAP_DANCE_PREVIEW
	return feature.active();
#else
	return transaction.active();
#endif
}
#ifdef SS44_FIDO_LOCAL_PRESENCE
bool acceptsFidoSettings(const FidoPresenceConfig& policy){
#ifdef SS44_COMPACT_HISTORY_PREVIEW
	if(!policy.withinReservedKeys(FidoCaptureMask)){ return false; }
#endif
	return policy.valid(ConfigExternalApproval?0u:approvalSettings.policy().gesture.keys);
}
// 保護設定の変更前に旧捕捉を終了し、承認ブリッジと実Masterの方針を同時に切り替える。
bool applyFidoSettings(const FidoPresenceConfig& policy){
	const auto now=to_ms_since_boot(get_absolute_time());
	if(get_core_num()!=0 || managerAccess.mode()!=ManagerMode::Secure || !session.matches(keycore_usb_generation(),available()) || !authIdle() || !inputsIdle(now) || !usbQuiet() || writeToken || transactionActive() || approvalFlow.operationPending() || approvalFlow.state()==SaveState::Pending || approvalFlow.state()==SaveState::CommitUncertain || !acceptsFidoSettings(policy)){ return false; }
	if(!configurePresence({policy.presence,ConfigAllowedKeys,false,false,readFidoPresence})){ return false; }
	finishFidoCapture(false); approvalHid.reset(); approvalButton.reset(); entryGesture.reset(); releaseTracked=false; releaseMask=0; heldSaveReserved=false; return true;
}
#endif
bool acceptsApprovalSettings(const ConfigApprovalPolicy& policy){
	if(!policy.valid(ApprovalPolicyAllowed) || (policy.style==ConfigApprovalStyle::Held && ConfigApprovalSource!=1)){ return false; }
#ifdef SS44_COMPACT_HISTORY_PREVIEW
	// 外部承認入力のbit0は物理マトリクスの予約キーではない。
	if(!ConfigExternalApproval && (policy.gesture.keys&~ConfigApprovalKeys)){ return false; }
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
	if(!ConfigExternalApproval && !fidoConfig().valid(policy.gesture.keys)){ return false; }
#endif
	return true;
}
// Secureの保護設定サービスだけが呼ぶ。入力停止と保存排他は適用直前にも検査する。
bool applyApprovalSettings(const ConfigApprovalPolicy& policy){
	const auto now=to_ms_since_boot(get_absolute_time());
	if(get_core_num()!=0 || managerAccess.mode()!=ManagerMode::Secure || !session.matches(keycore_usb_generation(),available()) || !authIdle() || !inputsIdle(now) || !usbQuiet() || writeToken || transactionActive() || !acceptsApprovalSettings(policy)){ return false; }
	if(!approvalFlow.configure(policy.gesture,policy.waitMs,policy.sessionMs,policy.saveMs)){ return false; }
	approvalHid.configureApproval(policy.gesture,static_cast<std::uint8_t>(policy.style)); approvalButton.reset(); heldSaveReserved=false; entryGesture.reset(); releaseTracked=false; releaseMask=0; return true;
}
bool saveFormatSupported(){
#ifdef SS44_HISTORY48_PREVIEW
	return approvalStore.ready();
#elif defined(SS44_TAP_DANCE_PREVIEW)
	// KCKMにはTap Danceを含められないため、消失を伴う保存を拒否する。
	return master.danceCount()==0;
#else
	return true;
#endif
}
bool managerAdmits(ManagerOperation op,bool physical){
	return managerAccess.admit(op,{ManagerTransport::ConfigHid,false,false,physical,false,managerAccess.generation()});
}
bool heldApproval(){ return approvalSettings.policy().style==ConfigApprovalStyle::Held; }
// GP8はIRQ停止中も実ピンを確認できる。BOOTSEL押下中のFlash書込みは許可しない。
bool buttonReady(std::uint32_t now){
	if(!ConfigExternalApproval){ return true; }
#if SS44_CONFIG_APPROVAL_SOURCE == 1
	const auto pin=approvalGpio.readOwned();
	if(heldApproval()){ return pin==ConfigPinState::Pressed && approvalButton.pressed(now); }
	return pin==ConfigPinState::Released && approvalButton.released(now);
#else
	return approvalButton.released(now);
#endif
}
// IRQガードからも使うため接続の更新や予約解除を行わない。
ApprovedSaveEvidence approvalEvidence(std::uint32_t now){
	const auto generation=keycore_usb_generation();
	const bool heldRequired=heldApproval() && !approvalFlow.waiting() && approvalFlow.noticeRemaining(now)!=0;
	const bool eligible=session.matches(generation,available()) && authIdle() && managerAccess.mode()==ManagerMode::Basic && (!ConfigExternalApproval || approvalButton.fresh(now)) && (!heldRequired || buttonReady(now));
	const bool saveReserved=approvalFlow.state()==SaveState::Pending;
	const bool reserved=saveReserved || approvalFlow.operationPending();
	SaveReadiness ready=SaveReadiness::Waiting;
	std::uint32_t raw=0;
	const bool localKnown=master.localRawMask(now,raw);
	const auto permittedLocal=ConfigExternalApproval?0u:approvalSettings.policy().gesture.keys;
	const bool otherLocal=localKnown && (raw&~permittedLocal);
	bool sourceKnown=localKnown;
	if(ConfigExternalApproval){ sourceKnown=approvalButton.raw(now,raw); }
	const bool restarted=releaseTracked && sourceKnown && (raw&~releaseMask);
	if(!eligible || (saveReserved && !saveFormatSupported()) || (reserved && ((linkOk && splitBus().remoteRawActive(now)) || restarted || otherLocal))){ ready=SaveReadiness::Cancel; }
	else if(inputsIdle(now) && usbQuiet() && buttonReady(now)){ ready=SaveReadiness::Ready; }
	return {{generation,managerAccess.generation(),eligible},now,ready,transactionActive()};
}
// HIDコールバックでも期限・競合を確認し、次回走査まで失効を遅らせない。
void refreshApprovalMode(std::uint32_t now){
	if(managerAccess.mode()!=ManagerMode::Basic){ return; }
	const auto e=approvalEvidence(now);
	const bool allowed=approvalFlow.sessionAllowed(e);
	if(!e.context.eligible || (!approvalFlow.waiting() && !allowed) || (heldSaveReserved && approvalFlow.state()!=SaveState::Pending)){ approvalFlow.cancel(e); managerAccess.stop(); entryGesture.reset(); releaseTracked=false; releaseMask=0; heldSaveReserved=false; }
}
bool samplePermission(std::uint32_t now){ refreshApprovalMode(now); return managerAdmits(ManagerOperation::ApplyKeymap,approvalFlow.mayEdit(approvalEvidence(now))); }
void updateApproval(std::uint32_t now){
	const auto e=approvalEvidence(now);
	// 追加承認に使用した押下は解放方向だけを許し、解放後の再押下・別キーを取り消す。
	std::uint32_t raw=0;
	if((approvalFlow.readyToSave() || approvalFlow.operationApproved()) && (ConfigExternalApproval?approvalButton.raw(now,raw):master.localRawMask(now,raw))){
		if(!releaseTracked){ releaseMask=approvalSettings.policy().gesture.keys; releaseTracked=true; }
		if(raw&~releaseMask){ approvalFlow.cancel(e); }
		else{ releaseMask=raw; }
	}
	if(approvalFlow.state()!=SaveState::Pending && !approvalFlow.operationPending()){ releaseTracked=false; releaseMask=0; }
	LocalPhysicalSample sample;
	const bool fresh=master.takeEntryPhysical(now,sample);
	if(managerAccess.mode()==ManagerMode::Basic){
		entryGesture.reset();
		refreshApprovalMode(now);
		return;
	}
	if(!fresh || !session.matches(e.context.usb,available()) || !authIdle() || (ConfigExternalApproval && !approvalButton.released(now))){ entryGesture.reset(); return; }
	if(entryGesture.sample(e.context.usb,true,sample.raw,sample.stable,now) && managerAccess.select(ManagerMode::Basic,true)){
		if(!approvalFlow.beginSession(approvalEvidence(now))){ managerAccess.stop(); }
	}
}
ApprovedSaveEvidence writeEvidence(){
	auto e=approvalEvidence(to_ms_since_boot(get_absolute_time()));
	if(!writeToken || approvalHid.pendingReceipt(e.context.usb)!=writeToken || !keycore_usb_save_permitted(BoardId,writeToken)){ e.readiness=SaveReadiness::Cancel; }
	return e;
}
#ifdef SS44_HISTORY48_PREVIEW
HistoryApplyEvidence historyApplyEvidence(){ const auto e=writeEvidence(); return {e.now,e.readiness==SaveReadiness::Ready && e.context.eligible && !e.transactionActive,splitBus().remoteRawReleased(e.now,master.inputDebounceMs())}; }
#endif
#endif
// 共有mutex取得後と各物理操作直前にだけ使用する。USB処理・Flash処理を呼ばない。
#ifdef SS44_MANAGER_NCM_PREVIEW
bool webWriteCheck();
#endif
bool writeCheck(){
#ifdef SS44_MANAGER_NCM_PREVIEW
	return webWriteCheck();
#else
#if SS44_CONFIG_APPROVAL_SOURCE == 1
	if(!buttonReady(to_ms_since_boot(get_absolute_time()))){ return false; }
#endif
	const auto e=writeEvidence();
	return approvalFlow.writePermitted(e) && managerAdmits(ManagerOperation::SaveKeymap,true);
#endif
}
#elif defined(SS44_APPROVAL_HOST_PREVIEW)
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
#ifdef SS44_MANAGER_NCM_PREVIEW
// 設定HIDと排他的なNCM評価版。通常の入力とFIDO処理を共用する。
struct WebBoard {
	std::uint32_t clock(){ return to_ms_since_boot(get_absolute_time()); }
	bool ready(){ return get_core_num()==0 && session.matches(keycore_usb_generation(),available()) && authIdle() && approvalStore.ready(); }
	bool random(std::uint8_t* out,std::size_t n){ return random_fill_iterator(nullptr,out,n)==0; }
	bool idle(std::uint32_t now){ return inputsIdle(now) && usbQuiet(); }
	bool remoteReleased(std::uint32_t now){ return linkOk && splitBus().remoteRawReleased(now,master.inputDebounceMs()); }
	bool remoteActive(std::uint32_t now){ return linkOk && splitBus().remoteRawActive(now); }
	bool physicalConflict(std::uint32_t now){ std::uint32_t raw=0; return !master.localRawMask(now,raw) || raw || remoteActive(now); }
	bool flashAvailable(){ return keycore_flash_peer_available(); }
	void capture(std::uint32_t mask){ master.requestLocalCapture(mask); }
	bool takeApproval(std::uint32_t now,LocalPhysicalSample& sample){ return master.takeLocalPhysical(now,sample); }
	bool takeEntry(std::uint32_t now,LocalPhysicalSample& sample){ return master.takeEntryPhysical(now,sample); }
};
std::uint64_t webDeviceId(){
	pico_unique_board_id_t id; pico_get_unique_board_id(&id); std::uint64_t value=0;
	for(std::size_t i=0;i<sizeof(id.id) && i<8;++i){ value|=std::uint64_t(id.id[i])<<(i*8); } return value;
}
auto& web(){ static WebBoard board; static ManagerNcm<WebBoard,ManagerRuntime,decltype(approvalStore)> runtime(managerAccess,board,importRuntime,importScratch,approvalStore,webDeviceId()); return runtime; }
void resetWeb(){ web().reset(); }
bool webWriteCheck(){ return web().writeCheck(); }
#endif
}
#ifdef KEYCORE_RESERVED_FLASH_PORT
// 上流の起動時読取り区間からだけ復元する。設定Flashの書込み経路は接続しない。
extern "C" bool keycore_restore_at_boot(void){
	if(initialized || get_core_num()!=0){ return false; }
#ifdef SS44_HISTORY48_PREVIEW
#ifdef SS44_COMPACT_HISTORY_PREVIEW
	return approvalStore.restoreAtBoot(webDeviceId());
#else
	return approvalStore.restoreAtBoot();
#endif
#else
	static StartupRestore<KeyCount*Layers> restore;
	Rp2040FlashPort reader;
	return restore.restore(dynamic,BoardId,reader);
#endif
}
#endif
#ifdef SS44_APPROVAL_HOST_PREVIEW
// 信頼済み本体処理を模擬する試験専用入口。設定HIDには公開しない。
extern "C" bool keycore_ss44_test_begin_approval(void){
	InterruptLock lock;
	return approvalFlow.beginSession(approvalEvidence(to_ms_since_boot(get_absolute_time())));
}
#endif
#if defined(SS44_APPROVAL_SAVE_PREVIEW) && SS44_CONFIG_APPROVAL_SOURCE == 2
// 上流のcore間ロックアウト済み読取り結果のみ使用する。認証承認とは分離する。
extern "C" void keycore_ss44_config_bootsel_sample(std::uint32_t now,bool pressed){
	if(get_core_num()!=0 || !authIdle() || !available()){ approvalButton.reset(); return; }
	approvalButton.sample(pressed,now);
}
#endif
#ifdef SS44_NKRO_PREVIEW
// キーボードのGET_REPORTだけに応答し、FIDO・設定HIDには影響させない。
extern "C" std::uint16_t keycore_ss44_nkro_get(std::uint8_t* out,std::uint16_t capacity){
	if(!out || !available()){ return 0; }
	const auto report=keycore::keyboardWireReport(master.nkroSnapshot(),static_cast<keycore::KeyboardProtocol>(tud_hid_n_get_protocol(ITF_HID_KB)));
	if(!report.size || capacity<report.size){ return 0; }
	std::copy_n(report.bytes.data(),report.size,out); return static_cast<std::uint16_t>(report.size);
}
#endif
extern "C" void keycore_keyboard_task(void){
	if(!initialized){
		gpio.init(); linkOk=port.init(38400); initialized=true;
#ifdef SS44_FIDO_LOCAL_PRESENCE
		// 未設定・不正設定ではブリッジが要求を拒否する。BOOTSELへ暗黙に戻さない。
		if(!configurePresence({fidoConfig().presence,ConfigAllowedKeys,false,false,readFidoPresence})){ blockPresenceConfiguration(); }
#endif
	}
	const auto now=to_ms_since_boot(get_absolute_time());
#if defined(SS44_APPROVAL_SAVE_PREVIEW) && SS44_CONFIG_APPROVAL_SOURCE == 1
	const auto pin=approvalGpio.sample();
	if(!authIdle() || !available() || pin==ConfigPinState::Unavailable){ approvalButton.reset(); }
	else{ approvalButton.sample(pin==ConfigPinState::Pressed,now); }
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	if(master.entropyBlocked()){ const bool eligible=entropyEligible(); entropyCapture.poll(time_us_64(),keycore_usb_generation(),eligible,master.localEntropyReleased(now)); }
#endif
#if defined(SS44_APPROVAL_HOST_PREVIEW) || defined(SS44_APPROVAL_SAVE_PREVIEW)
	syncSession();
#ifdef SS44_MANAGER_NCM_PREVIEW
	if(authIdle()){ web().beforeScan(now); }
	else{ resetWeb(); if(!presenceActive()){ master.requestLocalCapture(0); } }
#elif defined(SS44_FIDO_LOCAL_PRESENCE)
	if(!presenceActive()){ approvalFlow.beforeScan(approvalEvidence(now)); }
#else
	approvalFlow.beforeScan(approvalEvidence(now));
#endif
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
	master.macroConnection(session.matches(keycore_usb_generation(),available()) && authIdle());
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
	beforeFidoScan(now);
#endif
#ifdef SS44_TAP_DANCE_PREVIEW
	// 右側の切断取消を左側の新規押下より先に処理する。
	if(linkOk){ splitBus().step(now,[](Event e){ master.remote(e); },master.inputDebounceMs()); }
	gpio.scan(master,now,50);
#else
	gpio.scan(master,now,50);
	if(linkOk){ splitBus().step(now,[](Event e){ master.remote(e); },master.inputDebounceMs()); }
#endif
#if (defined(SS44_APPROVAL_HOST_PREVIEW) || defined(SS44_APPROVAL_SAVE_PREVIEW)) && !defined(SS44_MANAGER_NCM_PREVIEW)
#ifdef SS44_FIDO_LOCAL_PRESENCE
	if(!presenceActive()){ approvalFlow.afterScan(approvalEvidence(to_ms_since_boot(get_absolute_time()))); }
#else
	approvalFlow.afterScan(approvalEvidence(to_ms_since_boot(get_absolute_time())));
#endif
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
	afterFidoScan(to_ms_since_boot(get_absolute_time()));
#endif
	master.tick(now);
#ifdef SS44_MANAGER_NCM_PREVIEW
	web().afterScan(to_ms_since_boot(get_absolute_time()));
#endif
	syncSession();
	if(!available()){ return; }
	auto& queue=master.reports();
	if(session.connect(available(),resetFeature)){
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
		if(!master.entropyBlocked()){ queue.resync(); }
#else
		queue.resync();
#endif
	}
	if(!syncSession()){ return; }
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	if(master.entropyBlocked()){
		if(!entropyCapture.blocked() && entropyEligible() && master.finishEntropyInput(now,splitBus().remoteRawReleased(now,master.inputDebounceMs()))){ queue.resync(); }
		return;
	}
#endif
#if defined(SS44_RAM_CONFIG_PREVIEW) && !defined(SS44_MANAGER_NCM_PREVIEW)
	const auto current=to_ms_since_boot(get_absolute_time());
#ifdef SS44_APPROVAL_SAVE_PREVIEW
	if(ConfigExternalApproval){ std::uint32_t raw=0,stable=0; if(approvalButton.take(current,raw,stable)){ approvalFlow.sampleExternal(approvalEvidence(current),raw,stable); } }
	updateApproval(current);
#endif
	const bool allowed=samplePermission(current);
	#ifdef SS44_APPROVAL_SAVE_PREVIEW
	approvalHid.tick(approvalEvidence(current),allowed,authIdle() && inputsIdle(current) && buttonReady(current));
#else
	feature.tick(keycore_usb_generation(),current,allowed,authIdle() && inputsIdle(current));
#endif
#endif
#ifdef SS44_COMBO_MACRO_PREVIEW
	master.macroConnection(authIdle()); master.tickMacro(now,tud_hid_n_ready(ITF_HID_KB));
#endif
#ifdef SS44_NKRO_PREVIEW
	keycore::KeyboardWireReport report;
	if(queue.select(static_cast<keycore::KeyboardProtocol>(tud_hid_n_get_protocol(ITF_HID_KB))) && queue.next(report) && tud_hid_n_ready(ITF_HID_KB) && tud_hid_n_report(ITF_HID_KB,0,report.bytes.data(),static_cast<std::uint16_t>(report.size))){ queue.pop(); }
#else
	const auto* r=queue.front();
	if(r && tud_hid_n_ready(ITF_HID_KB) && tud_hid_n_keyboard_report(ITF_HID_KB,0,r->mods,r->keys.data())){ queue.pop(); }
#endif
}
#ifdef SS44_FIDO_LOCAL_PRESENCE
// 物理承認の結果だけを示す。認証処理全体の成功や本人認証の成立を表さない。
extern "C" bool keycore_ss44_presence_notice(std::uint32_t now,std::uint8_t* color,std::uint8_t* brightness){
	if(!color || !brightness || fidoConfig().notice==FidoNoticeStyle::None || !session.matches(keycore_usb_generation(),available())){ return false; }
	std::uint8_t selected=0;
	bool on=false;
	switch(presenceNotice(now)){
	case PresenceEvent::Waiting: selected=5; on=now%600u<400u; break;
	case PresenceEvent::Accepted: selected=6; on=true; break;
	case PresenceEvent::Cancelled: selected=7; on=now%600u<150u; break;
	case PresenceEvent::TimedOut: selected=3; on=now%1000u<150u || (now%1000u>=300u && now%1000u<450u); break;
	case PresenceEvent::Failed: selected=3; on=now%300u<150u; break;
	default: return false;
	}
	if(fidoConfig().notice==FidoNoticeStyle::Mono){ selected=4; }
	*color=0; *brightness=0;
	if(on){ *color=selected; *brightness=4; }
	return true;
}
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
// 信頼済みの明示操作からキーボードタスクと同じ実行文脈で呼ぶ。
extern "C" bool keycore_entropy_capture_begin(void){
	const auto now=to_ms_since_boot(get_absolute_time());
	if(master.entropyBlocked() || !entropyEligible() || !inputsIdle(now) || keycore_rng_available()!=0){ return false; }
	resetFeature();
	if(!entropyCapture.begin(time_us_64(),keycore_usb_generation(),true,true)){ return false; }
	if(master.beginEntropyInput(now,splitBus().remoteRawReleased(now,master.inputDebounceMs()),entropyEdge)){ return true; }
	entropyCapture.cancel(); return false;
}
extern "C" bool keycore_entropy_capture_finish(void){
	const bool eligible=entropyEligible();
	return entropyCapture.finish(time_us_64(),keycore_usb_generation(),eligible,[](const std::uint8_t* data,std::size_t size){ return keycore_rng_supplement(data,size)==0; });
}
extern "C" void keycore_entropy_capture_cancel(void){ entropyCapture.cancel(); }
extern "C" bool keycore_entropy_capture_blocked(void){ return master.entropyBlocked(); }
#endif
#ifndef SS44_MANAGER_NCM_PREVIEW
// 明示実験版だけ設定変更を許す。承認保存版のFlash操作は外側タスクに限定する。
extern "C" void keycore_config_set(const uint8_t* data,uint16_t size){
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	if(master.entropyBlocked()){ feature.reset(); return; }
#endif
#ifdef SS44_RAM_CONFIG_PREVIEW
	InterruptLock lock;
	if(!keycore_usb_set_consume(ITF_CONFIG,size) || !syncSession()){ resetFeature(); return; }
	const auto now=to_ms_since_boot(get_absolute_time());
	const bool allowed=samplePermission(now);
	bool idle=authIdle() && inputsIdle(now) && usbQuiet();
#ifdef SS44_APPROVAL_SAVE_PREVIEW
	idle=idle && buttonReady(now);
	const auto e=approvalEvidence(now);
	const bool saveAllowed=saveFormatSupported() && managerAdmits(ManagerOperation::SaveKeymap,approvalFlow.sessionAllowed(e));
	if(approvalFlow.state()!=SaveState::Pending && !approvalFlow.operationPending()){ releaseTracked=false; releaseMask=0; }
	if(!approvalHid.set(data,size,e,allowed,idle,saveAllowed,e.context.eligible && managerAdmits(ManagerOperation::ReadKeymap,false),e.context.eligible && managerAdmits(ManagerOperation::ApplyKeymap,true))){ resetFeature(); return; }
	if(heldApproval() && approvalFlow.state()==SaveState::Pending){ heldSaveReserved=true; }
	if(approvalHid.takeLock()){ entryGesture.reset(); releaseTracked=false; releaseMask=0; heldSaveReserved=false; if(managerAccess.mode()!=ManagerMode::Restricted){ managerAccess.stop(); } }
#else
	feature.set(data,size,keycore_usb_generation(),now,allowed,idle);
#endif
#else
	if(!syncSession()){ return; }
	feature.set(data,size,false,inputsIdle(to_ms_since_boot(get_absolute_time())));
#endif
	syncSession();
}
extern "C" uint16_t keycore_config_get(uint8_t* data,uint16_t size){
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	if(master.entropyBlocked()){ return 0; }
#endif
	if(!syncSession()){ return 0; }
#ifdef SS44_APPROVAL_SAVE_PREVIEW
	InterruptLock lock;
	const auto now=to_ms_since_boot(get_absolute_time());
	refreshApprovalMode(now);
	const auto e=approvalEvidence(now);
	const auto n=approvalHid.get(ITF_CONFIG,data,size,e.context.usb,e.context.eligible && managerAdmits(ManagerOperation::ReadKeymap,false));
#else
	const auto n=feature.get(data,size);
#endif
	if(!syncSession()){ return 0; }
	return static_cast<uint16_t>(n);
}
#endif

// 予約・物理承認・USB応答完了を別々に検査し、外側core0ループで1段階だけ実行する。
#ifdef SS44_APPROVAL_SAVE_PREVIEW
// 将来のSecure管理サービスは同一実行文脈でこの設定オブジェクトを使用する。
keycore::ConfigNoticeSettings& ss44::configNoticeSettings(){ return noticeSettings; }
#ifndef SS44_MANAGER_NCM_PREVIEW
keycore::ConfigApprovalSettings& ss44::configApprovalSettings(){ return approvalSettings; }
#ifdef SS44_FIDO_LOCAL_PRESENCE
ss44::FidoPresenceSettings& ss44::fidoPresenceSettings(){ return fidoSettings; }
#endif
#endif
// 上流LEDタスク専用。設定承認とは独立し、認証や切断の通知を上書きしない。
extern "C" bool keycore_ss44_config_notice(std::uint32_t now,std::uint8_t* color,std::uint8_t* brightness){
	if(!color || !brightness || !session.matches(keycore_usb_generation(),available()) || !authIdle()){ return false; }
	ConfigNotice state=ConfigNotice::None;
#ifdef SS44_MANAGER_NCM_PREVIEW
	if(!approvalStore.ready()){ state=ConfigNotice::Uncertain; }
	else if(managerAccess.mode()==ManagerMode::Basic){
		if(web().waiting()){ state=ConfigNotice::SaveWaiting; }
		else if(web().writing()){ state=ConfigNotice::Saving; }
		else{ state=ConfigNotice::SessionActive; }
	}
#else
	if(approvalFlow.state()==SaveState::CommitUncertain){ state=ConfigNotice::Uncertain; }
	else if(managerAccess.mode()==ManagerMode::Basic && approvalFlow.noticeRemaining(now)){
		if(approvalFlow.state()==SaveState::Pending){
			if(approvalFlow.waiting()){ state=ConfigNotice::SaveWaiting; }else{ state=ConfigNotice::Saving; }
		}else if(approvalFlow.waiting()){ state=ConfigNotice::SessionWaiting; }
		else{ state=ConfigNotice::SessionActive; }
	}
#endif
	ConfigNoticeFrame frame;
	if(!configNoticeFrame(state,noticeSettings.policy(),now,false,frame)){ return false; }
	*color=frame.color; *brightness=frame.brightness; return true;
}
extern "C" void keycore_save_outer_task(void){
#ifdef SS44_MANAGER_NCM_PREVIEW
	if(get_core_num()==0 && syncSession()){ web().advance(); }
#else
	if(get_core_num()!=0 || writeToken || !syncSession()){ return; }
	const auto e=approvalEvidence(to_ms_since_boot(get_absolute_time()));
	if(!approvalFlow.readyToSave() || e.readiness!=SaveReadiness::Ready || !keycore_flash_peer_available()){ return; }
	const auto token=approvalHid.pendingReceipt(e.context.usb);
	if(!approvalHid.take(e.context.usb,token,true)){ return; }
	writeToken=token;
	struct Clear { ~Clear(){ writeToken=0; keycore_usb_save_revoke(); } } clear;
	approvalFlow.step(writeEvidence);
	if(heldSaveReserved && approvalFlow.state()!=SaveState::Pending){ refreshApprovalMode(to_ms_since_boot(get_absolute_time())); }
#endif
}
#endif
#ifdef SS44_MANAGER_NCM_PREVIEW
extern "C" { std::uint8_t tud_network_mac_address[6]{}; }
extern "C" int lwip_itf_init(){
	pico_unique_board_id_t id; pico_get_unique_board_id(&id); std::fill_n(tud_network_mac_address,6,0); tud_network_mac_address[0]=2;
	for(std::size_t i=0;i<sizeof(id.id);++i){ tud_network_mac_address[1+i%5]^=id.id[i]; }
	return web().start(tud_network_mac_address)?0:-1;
}
extern "C" void service_traffic(){ web().poll(); }
extern "C" void keycore_ncm_reset(){ web().usbReset(); }
extern "C" void keycore_ncm_alternate(bool enabled){ web().alternate(enabled); }
extern "C" bool tud_network_recv_cb(const std::uint8_t* src,std::uint16_t size){ return web().receive(src,size); }
extern "C" std::uint16_t tud_network_xmit_cb(std::uint8_t* dst,void* ref,std::uint16_t size){ return web().copyTransmit(dst,ref,size); }
extern "C" void tud_network_init_cb(){ web().usbReset(); }
#endif
