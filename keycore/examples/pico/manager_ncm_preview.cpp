#include <pico/stdlib.h>
#include "config_pin.hpp"
#include <pico/unique_id.h>
#include <lwip/init.h>
#include <lwip/timeouts.h>
#include <keycore/config_gesture.hpp>
#include <keycore/manager_http_ui.hpp>
#include <keycore/manager_http_router.hpp>
#include <debounce.hpp>
#include "manager_tinyusb_ncm.hpp"
#include "manager_ncm_netif.hpp"
#include "manager_lwip_basic.hpp"
#if defined(KEYCORE_MANAGER_NCM_AUTO_START) || defined(KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC)
#include "manager_ncm_probe.hpp"
#endif
#include "entropy/rng_service.h"
#include "entropy/capture_control.h"
#if !defined(KEYCORE_MANAGER_NCM_PREVIEW) || !defined(KEYCORE_ENTROPY_EXPERIMENTAL_ROSC)
#error Manager NCM preview requires the isolated entropy evaluation build
#endif
extern "C" bool is_busy(void);
extern "C" bool is_req_button_pending(void);
extern "C" bool keycore_manager_preview_read_keymap(std::uint8_t*,std::size_t,std::size_t*);
extern "C" { std::uint8_t tud_network_mac_address[6]{}; }
using namespace keycore;
namespace {
// Pico 1試験ボードの専用設定操作。通常キー、CTAP物理承認とは別に扱う。
constexpr unsigned ConfigPin=PicoConfigPin;
struct Service {
	ManagerAccess& access;
	ManagerTinyUsbNcmLink& link;
	ConfigGesture gesture{{ConfigGestureKind::SingleHold,1,3000,150},1};
	Debounce debounce;
	std::uint32_t since=0;
#ifdef KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC
	// 実測値だけを保持し、操作の成立条件には使用しない。
	bool sampled=false,lastRaw=false,lastStable=false,lastEligible=false;
	std::uint32_t lastScan=0,lowSince=0,maxLowMs=0,maxGapMs=0,maxHeldGapMs=0;
	unsigned edges=0,blocked=0,fired=0,selected=0;
	void observe(bool raw,bool eligible,std::uint32_t now){
		if(sampled){
			const auto gap=now-lastScan; if(gap>maxGapMs){ maxGapMs=gap; }
			if(raw && lastRaw && gap>maxHeldGapMs){ maxHeldGapMs=gap; }
			if(raw!=lastRaw){ ++edges; }
		}
		if(raw){
			if(!sampled || !lastRaw){ lowSince=now; }
			const auto duration=now-lowSince; if(duration>maxLowMs){ maxLowMs=duration; }
			if(!eligible){ ++blocked; }
		}
		sampled=true; lastScan=now; lastRaw=raw; lastStable=debounce.stable; lastEligible=eligible;
	}
#endif
#ifdef KEYCORE_MANAGER_NCM_AUTO_START
	std::uint32_t autoStartedGeneration=0;
#endif
	static bool canRead(void* ctx,const ManagerHttpPeer& p,std::uint32_t){
		auto& self=*static_cast<Service*>(ctx);
		return self.access.admit(ManagerOperation::ReadKeymap,{p.transport,false,false,false,false,p.generation});
	}
	static ManagerHttpStatus read(void* ctx,const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& written){
		using S=ManagerHttpStatus; written=0;
		if(r.body.size){ return S::Invalid; }
		if(!canRead(ctx,p,now)){ return S::Denied; }
		if(!keycore_manager_preview_read_keymap(out,cap,&written)){ return S::Failed; }
		return S::Ok;
	}
	// 評価版は読取り専用ルート以外を登録しない。
	const ManagerHttpRoute routes[1]={{this,[](const ManagerHttpRequest& r){ return r.post && r.path.equals("/api/v1/keymap"); },read,canRead,nullptr,nullptr}};
	ManagerHttpRouter<1> router{access,routes};
	std::uint32_t clock() const{ return to_ms_since_boot(get_absolute_time()); }
	void expire(){
		if(access.mode()==ManagerMode::Basic && (!link.sample().ready || clock()-since>=300000u || keycore_entropy_capture_blocked() || keycore_rng_available()!=0)){ access.stop(); gesture.reset(); }
	}
	void physical(){
		expire(); const auto state=link.sample(); const auto now=clock(); const bool raw=!gpio_get(ConfigPin);
		debounce.update(raw,now,5);
		const bool eligible=state.ready && !is_busy() && !is_req_button_pending() && !keycore_entropy_capture_blocked() && keycore_rng_available()==0;
		// 物理診断版は観測のみを行い、通常のジェスチャー判定を変更しない。
#ifdef KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC
		observe(raw,eligible,now);
#endif
		// 明示診断版だけ、リンク同期後に1 USB世代につき一度だけ読取り専用Basicを開始する。
#ifdef KEYCORE_MANAGER_NCM_AUTO_START
		if(eligible && state.generation && autoStartedGeneration!=state.generation){
			autoStartedGeneration=state.generation;
			if(access.mode()==ManagerMode::Restricted && access.select(ManagerMode::Basic,true)){ since=now; }
			gesture.reset();
			return;
		}
#endif
		if(!gesture.sample(state.generation,eligible,raw?1u:0u,debounce.stable?1u:0u,now)){ return; }
#ifdef KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC
		++fired;
#endif
		if(access.mode()==ManagerMode::Basic){ access.stop(); }else if(access.select(ManagerMode::Basic,true)){
			since=now;
#ifdef KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC
			++selected;
#endif
		}
	}
	bool random(std::uint8_t* p,std::size_t n){ return keycore_rng_fill(p,n)==0; }
	bool linkPermit(const ManagerHttpPeer& p){
		expire(); return link.sample().ready && p.usbManagement && p.channel && p.transport==ManagerTransport::Http && access.admit(ManagerOperation::PublicInfo,{p.transport,false,false,false,false,p.generation});
	}
	bool render(const ManagerHttpRequest& r,const ManagerHttpPeer& p,const char* csrf,char* out,std::size_t cap,std::size_t& written){
		return linkPermit(p) && router.beginUi(p) && ManagerHttpUi::render(r,access,p.transport,p.usbManagement,p.channel,p.generation,csrf,out,cap,written)==ManagerUiResult::Ok;
	}
	ManagerHttpStatus api(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& written){
		if(!linkPermit(p)){ written=0; return ManagerHttpStatus::Denied; }
		return router.dispatch(r,p,now,out,cap,written);
	}
	bool permit(const ManagerHttpPeer& p){ return linkPermit(p) && router.permit(p,clock()); }
	void responseComplete(std::uint64_t id,bool ok){ expire(); router.responseComplete(id,ok && link.sample().ready,clock()); }
	void channelClosed(std::uint64_t id){ router.channelClosed(id,clock()); }
};
struct Runtime {
	ManagerAccess access{{true,false,false},{false,ManagerSettingApproval::Session,ManagerSettingApproval::Session}};
	ManagerTinyUsbNcmLink link;
	struct netif net{};
	Service service{access,link};
	ManagerHttpChannel<> channel{access,"192.168.7.1","http://192.168.7.1","https://192.168.7.1",0,[](void* ctx,std::uint64_t id){ static_cast<Service*>(ctx)->channelClosed(id); },&service};
	ManagerHttpExchange<> exchange{channel};
	ManagerUsbHttp<> port{access,exchange,&net};
	ManagerLwipBasic<ManagerUsbHttp<>,Service> basic{port,service,net,[](void* ctx,std::uint64_t id,bool ok){ static_cast<Service*>(ctx)->responseComplete(id,ok); },&service};
	ManagerNcmNetif<ManagerTinyUsbNcmLink,decltype(basic)> network{net,link,basic};
	bool attempted=false,started=false;
#if defined(KEYCORE_MANAGER_NCM_AUTO_START) || defined(KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC)
	unsigned diagnosticStatus(){
		if(!started || !link.sample().ready){ return 8; }
		if(keycore_entropy_capture_blocked()){ return 5; }
		if(keycore_rng_available()!=0){ return 3; }
		if(is_busy() || is_req_button_pending()){ return 4; }
		if(access.mode()!=ManagerMode::Basic){ return 7; }
		if(!basic.listening()){ return 6; }
		return 2;
	}
	ManagerNcmProbe probe{net,[](void* ctx){ return static_cast<Runtime*>(ctx)->diagnosticStatus(); },this,[](void* ctx){
		auto& r=*static_cast<Runtime*>(ctx); auto& b=r.basic;
		ManagerNcmProbeDetails d{b.diagnosticEvent(),b.diagnosticAccepted(),b.diagnosticDelivered(),b.diagnosticFin()};
#ifdef KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC
		const auto& s=r.service;
		d.gpio=ConfigPin; d.raw=s.lastRaw; d.stable=s.lastStable; d.eligible=s.lastEligible;
		d.edges=s.edges; d.lowMs=s.maxLowMs; d.gapMs=s.maxGapMs; d.heldGapMs=s.maxHeldGapMs;
		d.blocked=s.blocked; d.fired=s.fired; d.selected=s.selected;
#endif
		return d;
	}};
#endif
};
Runtime& runtime(){ static Runtime instance; return instance; }
}
extern "C" int lwip_itf_init(){
	auto& r=runtime(); if(r.attempted){ return r.started?0:-1; } r.attempted=true;
	pico_unique_board_id_t id; pico_get_unique_board_id(&id);
	tud_network_mac_address[0]=2;
	for(std::size_t i=0;i<sizeof(id.id);++i){ tud_network_mac_address[1+i%5]^=id.id[i]; }
	lwip_init(); r.started=r.network.start(tud_network_mac_address); if(!r.started){ return -1; }
	return 0;
}
extern "C" void service_traffic(){
	auto& r=runtime(); if(!r.started){ return; }
	r.network.poll(); r.service.physical();
#if defined(KEYCORE_MANAGER_NCM_AUTO_START) || defined(KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC)
	const auto state=r.link.sample(); r.probe.poll(state.generation,state.ready,r.service.clock());
#endif
	sys_check_timeouts();
}
// 既存LEDタスクだけが表示を所有する。診断版は起動条件を段階別に表示する。
extern "C" unsigned keycore_manager_preview_led_status(){
	auto& r=runtime();
#ifdef KEYCORE_MANAGER_NCM_AUTO_START
	return r.diagnosticStatus();
#else
	if(!r.started || !r.link.sample().ready || is_busy() || is_req_button_pending() || keycore_entropy_capture_blocked()){ return 0; }
	if(r.access.mode()==ManagerMode::Basic){ return 2; }
	if(r.access.mode()==ManagerMode::Restricted){ return gpio_get(ConfigPin)?1u:9u; }
	return 0;
#endif
}
extern "C" void keycore_ncm_reset(){ runtime().link.reset(); }
extern "C" void keycore_ncm_alternate(bool enabled){ runtime().link.alternate(enabled); }
extern "C" bool tud_network_recv_cb(const std::uint8_t* src,std::uint16_t size){ return runtime().network.receive(src,size); }
extern "C" std::uint16_t tud_network_xmit_cb(std::uint8_t* dst,void* ref,std::uint16_t size){ return runtime().network.copyTransmit(dst,ref,size); }
extern "C" void tud_network_init_cb(){ runtime().link.reset(); }
