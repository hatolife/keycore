#pragma once
#include "manager_entropy_dispatch.hpp"
#include "capture_control.h"
#include <keycore/manager_owner_session.hpp>
#include <keycore/manager_http_peer.hpp>
namespace keycore {
// 信頼済みのUSB/TLSディスパッチャーから同じ実行文脈で使用する。
class ManagerEntropyCapture {
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	std::uint64_t channel_=0;
	std::uint32_t generation_=0, ownerId_=0;
	void clear(){ channel_=0; generation_=ownerId_=0; }
	void cancel(){ if(channel_){ keycore_entropy_capture_cancel(); } clear(); }
public:
	ManagerEntropyCapture(ManagerAccess& access,ManagerOwnerSession& owner):access_(access),owner_(owner){}
	ManagerEntropyCapture(const ManagerEntropyCapture&)=delete;
	ManagerEntropyCapture& operator=(const ManagerEntropyCapture&)=delete;
	// ログアウト・モード変更・切断で収集だけを取り消す。キーの復帰はボード側に任せる。
	void poll(std::uint32_t now){
		if(!channel_){ return; }
		if(access_.generation()!=generation_ || owner_.sessionId(channel_,now)!=ownerId_){ cancel(); }
		else if(!keycore_entropy_capture_blocked()){ clear(); }
	}
	void channelClosed(std::uint64_t channel){ if(channel && channel==channel_){ cancel(); } }
	template<std::size_t Capacity> ManagerEntropyResult dispatch(ManagerHttpSlot<Capacity>& slot,const ManagerEvidence& evidence,bool usbManagement,std::uint64_t channel,std::uint32_t now){
		using R=ManagerEntropyResult;
		poll(now);
		if(!usbManagement || !channel || !evidence.generation || evidence.generation!=access_.generation()){ return R::Denied; }
		ManagerHttpRequest request{};
		if(!slot.take(channel,evidence.generation,now,request)){ return R::Denied; }
		struct Release { ManagerHttpSlot<Capacity>& slot; std::uint64_t channel; ~Release(){ slot.finish(channel); } } release{slot,channel};
		return handle(request,{channel,evidence.generation,evidence.transport,usbManagement},now);
	}
	// 共通HTTP交換枠で取得済みの要求を処理する。受信枠の寿命は交換枠が管理する。
	ManagerEntropyResult handle(const ManagerHttpRequest& request,const ManagerHttpPeer& peer,std::uint32_t now){
		using R=ManagerEntropyResult;
		poll(now);
		if(!peer.usbManagement || !peer.channel || !peer.generation || peer.generation!=access_.generation()){ return R::Denied; }
		const auto channel=peer.channel;
		const ManagerEvidence evidence{peer.transport,false,false,false,false,peer.generation};
		if(request.path.equals("/api/v1/entropy-supplement")){
			return managerHttpEntropy(request,access_,evidence,peer.usbManagement,channel,[](const std::uint8_t* data,std::size_t size){ return keycore_rng_supplement(data,size)==0; });
		}
		const bool begin=request.path.equals("/api/v1/entropy-capture-begin"), finish=request.path.equals("/api/v1/entropy-capture-finish"), abort=request.path.equals("/api/v1/entropy-capture-cancel");
		if(!request.post || (!begin && !finish && !abort)){ return R::Unsupported; }
		if(request.body.size){ return R::Invalid; }
		if(evidence.transport!=ManagerTransport::VerifiedHttps || !owner_.admit(channel,ManagerOperation::CaptureEntropy,0,false,now)){ return R::Denied; }
		const auto id=owner_.sessionId(channel,now);
		if(!id){ return R::Denied; }
		if(begin){
			if(channel_ || keycore_entropy_capture_blocked() || !keycore_entropy_capture_begin()){ return R::Unavailable; }
			channel_=channel; generation_=evidence.generation; ownerId_=id; return R::Ok;
		}
		if(channel_!=channel || generation_!=evidence.generation || ownerId_!=id){ return R::Denied; }
		if(abort){ cancel(); return R::Ok; }
		const bool ok=keycore_entropy_capture_finish(); clear();
		if(!ok){ return R::Unavailable; }
		return R::Ok;
	}
};
}
