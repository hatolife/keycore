#pragma once
#include "manager_physical_approval.hpp"
#include "config_approval_policy.hpp"
#include "history_approval_store.hpp"
#include <manager_http_settings_service.hpp>
#include <keycore/manager_http_basic_configuration_page.hpp>
#include <manager_lwip_basic.hpp>
#include <manager_tinyusb_ncm.hpp>
#include <manager_ncm_netif.hpp>
#include <lwip/init.h>
#include <lwip/timeouts.h>
namespace ss44 {
// SS44の実設定サービスをNCMへ接続する。HID設定通信とSecureはこの評価構成では登録しない。
// Boardは信頼済みのcore0実走査・認証待機・USB静止・Flash排他・乱数を供給する。
template<class Board,class Runtime,class Store> class ManagerNcm {
	using Access=keycore::ManagerAccess;
	using Mode=keycore::ManagerMode;
	using Link=keycore::ManagerTinyUsbNcmLink;
	struct Port {
		Board& board; Link& link; Access& access;
		keycore::ManagerNcmSyncedEpoch epoch{};
		std::uint32_t clock(){ return board.clock(); }
		bool ready(){ return epoch.allows(link.sample()) && board.ready(); }
		bool random(std::uint8_t* p,std::size_t size){ return ready() && board.random(p,size) && ready(); }
		bool idle(std::uint32_t now){ return ready() && access.mode()==Mode::Basic && board.idle(now); }
		bool guard(){ return idle(clock()); }
		HistoryApplyEvidence current(){ const auto now=clock(); return {now,idle(now),board.remoteReleased(now)}; }
	};
	Access& access_;
	Board& board_;
	Link link_;
	struct netif net_{};
	Port port_{board_,link_,access_};
	keycore::ManagerOwnerSession owner_{access_};
	keycore::ManagerWriteCoordinator coordinator_{access_,owner_};
	ManagerPhysicalApproval approval_{coordinator_,ConfigApprovalGesture,ConfigAllowedKeys};
	keycore::ConfigGesture entry_{ConfigEntryGesture,ConfigAllowedKeys};
	using Settings=keycore::ManagerHttpSettingsService<Runtime,Store,Port>;
	Settings settings_;
	using Page=keycore::ManagerHttpBasicConfigurationPage<Port>;
	Page page_{access_,port_,settings_.configurationRoute(),settings_.historyRoute(),settings_.historyReadRoute()};
	keycore::ManagerHttpChannel<5120> channel_{access_,"192.168.7.1","http://192.168.7.1","https://192.168.7.1",4096,[](void* p,std::uint64_t id){ static_cast<Page*>(p)->channelClosed(id); },&page_,true};
	keycore::ManagerHttpExchange<5120,5120> exchange_{channel_};
	using Usb=keycore::ManagerUsbHttp<5120,5120>;
	Usb usb_{access_,exchange_,&net_};
	using Http=keycore::ManagerLwipBasic<Usb,Page>;
	Http http_{usb_,page_,net_,[](void* p,std::uint64_t id,bool ok){ static_cast<Page*>(p)->responseComplete(id,ok); },&page_};
	keycore::ManagerNcmNetif<Link,Http> network_{net_,link_,http_};
	std::uint32_t opened_=0;
	bool attempted_=false,started_=false,writeWindow_=false;
	void expire(){ if(access_.mode()==Mode::Basic && (!port_.ready() || port_.clock()-opened_>=ConfigSessionMs)){ reset(); } }
public:
	ManagerNcm(Access& access,Board& board,Runtime& runtime,typename Runtime::Legacy& scratch,Store& store,std::uint64_t device):access_(access),board_(board),settings_(runtime,scratch,store,port_,BoardId,device,access_,owner_,coordinator_){}
	ManagerNcm(const ManagerNcm&)=delete;
	ManagerNcm& operator=(const ManagerNcm&)=delete;
	bool start(const std::uint8_t* mac){ if(!attempted_){ attempted_=true; lwip_init(); started_=network_.start(mac); } return started_; }
	void reset(){ approval_.reset(); coordinator_.invalidate(); owner_.lock(); entry_.reset(); if(access_.mode()!=Mode::Restricted){ access_.stop(); } }
	void beforeScan(std::uint32_t now){ expire(); board_.capture(approval_.beforeScan(now,port_.ready() && access_.mode()==Mode::Basic)); }
	void afterScan(std::uint32_t now){
		expire(); LocalPhysicalSample sample{};
		const bool eligible=port_.ready();
		if(approval_.waiting() || approval_.approved()){
			entry_.reset(); const bool valid=eligible && board_.takeApproval(now,sample);
			approval_.afterScan(now,eligible,valid?&sample:nullptr,port_.idle(now),board_.remoteActive(now)); return;
		}
		if(coordinator_.writeActive()){ entry_.reset(); return; }
		const bool fresh=eligible && board_.takeEntry(now,sample);
		if(!fresh || !entry_.sample(link_.sample().generation,true,sample.raw,sample.stable,sample.now)){ if(!fresh){ entry_.reset(); } return; }
		if(access_.mode()==Mode::Basic){ reset(); }
		else if(access_.select(Mode::Basic,true)){ opened_=now; }
	}
	// 物理書込みは上流の外側core0ループでのみ1段階ずつ進める。
	void advance(){
		expire();
		if(!port_.ready() || access_.mode()!=Mode::Basic){ settings_.advance(); return; }
		if(coordinator_.writeActive() && (board_.physicalConflict(port_.clock()) || !coordinator_.activeWritePermitted(port_.clock()))){ coordinator_.invalidate(); settings_.advance(); return; }
		if(!board_.flashAvailable() || !port_.guard()){ return; }
		writeWindow_=true; settings_.advance(); writeWindow_=false;
	}
	bool writeCheck(){ return writeWindow_ && port_.guard() && coordinator_.activeWritePermitted(port_.clock()); }
	bool waiting() const{ return approval_.waiting(); }
	bool writing() const{ return coordinator_.writeActive(); }
	void poll(){
		if(!started_){ return; }
		// NCM再初期化後は旧承認を失効してから、新しいリンク世代の通信を開始する。
		if(port_.epoch.sync(link_.sample())){ reset(); }
		expire(); network_.poll(); sys_check_timeouts();
	}
	void usbReset(){ link_.reset(); }
	void alternate(bool enabled){ link_.alternate(enabled); }
	bool receive(const std::uint8_t* src,std::uint16_t size){ return network_.receive(src,size); }
	std::uint16_t copyTransmit(std::uint8_t* dst,void* ref,std::uint16_t size){ return network_.copyTransmit(dst,ref,size); }
};
}
