#pragma once
#include "manager_entropy_dispatch.hpp"
#include "capture_control.h"
#include <keycore/manager_owner_session.hpp>
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_http_router.hpp>
namespace keycore {
// 信頼済みのUSB/TLSディスパッチャーから同じ実行文脈で使用する。
class ManagerEntropyCapture {
	ManagerAccess& access_;
	ManagerOwnerSession& owner_;
	std::uint64_t channel_=0;
	std::uint32_t generation_=0, ownerId_=0;
	struct Response { ManagerHttpPeer peer{}; std::uint32_t owner=0; bool begin=false; } response_;
	static bool supplement(const ManagerHttpRequest& r){ return r.path.equals("/api/v1/entropy-supplement"); }
	static bool matches(const ManagerHttpRequest& r){ return r.post && (supplement(r) || r.path.equals("/api/v1/entropy-capture-begin") || r.path.equals("/api/v1/entropy-capture-finish") || r.path.equals("/api/v1/entropy-capture-cancel")); }
	bool permitResponse(const ManagerHttpPeer& p,std::uint32_t now){
		poll(now); const auto& q=response_.peer;
		if(!q.connection || p.connection!=q.connection || p.channel!=q.channel || p.generation!=q.generation || p.transport!=q.transport || !p.usbManagement || p.generation!=access_.generation()){ return false; }
		if(!response_.owner){ return access_.admit(ManagerOperation::SupplementEntropy,{p.transport,false,false,false,false,p.generation}); }
		if(p.transport!=ManagerTransport::VerifiedHttps || owner_.sessionId(p.channel,now)!=response_.owner){ return false; }
		return !response_.begin || (channel_==p.channel && generation_==p.generation && ownerId_==response_.owner && keycore_entropy_capture_blocked());
	}
	ManagerHttpStatus routeDispatch(const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::size_t& written){
		using S=ManagerHttpStatus; using R=ManagerEntropyResult; written=0;
		if(!matches(r)){ return S::NotFound; }
		if(response_.peer.connection || !p.connection){ return S::Denied; }
		const auto id=supplement(r)?0u:owner_.sessionId(p.channel,now);
		switch(handle(r,p,now)){
			case R::Ok: response_={p,id,r.path.equals("/api/v1/entropy-capture-begin")}; return S::Ok;
			case R::Invalid: return S::Invalid;
			case R::Denied: return S::Denied;
			case R::Unavailable: return S::Busy;
			case R::Unsupported: return S::NotFound;
		}
		return S::Failed;
	}
	void completeResponse(std::uint64_t connection,bool delivered,std::uint32_t now){
		if(!connection || connection!=response_.peer.connection){ return; }
		const bool ok=delivered && permitResponse(response_.peer,now);
		if(!ok && response_.begin && channel_==response_.peer.channel && generation_==response_.peer.generation && ownerId_==response_.owner){ cancel(); }
		response_={};
	}
	void clear(){ channel_=0; generation_=ownerId_=0; }
	void cancel(){ if(channel_){ keycore_entropy_capture_cancel(); } clear(); }
public:
	ManagerEntropyCapture(ManagerAccess& access,ManagerOwnerSession& owner):access_(access),owner_(owner){}
	ManagerEntropyCapture(const ManagerEntropyCapture&)=delete;
	ManagerEntropyCapture& operator=(const ManagerEntropyCapture&)=delete;
	// 共通ルーター経由の応答を通信番号・所有者世代へ拘束する。開始応答の消失時は収集を取り消す。
	ManagerHttpRoute route(){ return {this,matches,
		[](void* c,const ManagerHttpRequest& r,const ManagerHttpPeer& p,std::uint32_t now,std::uint8_t*,std::size_t,std::size_t& written){ return static_cast<ManagerEntropyCapture*>(c)->routeDispatch(r,p,now,written); },
		[](void* c,const ManagerHttpPeer& p,std::uint32_t now){ return static_cast<ManagerEntropyCapture*>(c)->permitResponse(p,now); },
		[](void* c,std::uint64_t id,bool ok,std::uint32_t now){ static_cast<ManagerEntropyCapture*>(c)->completeResponse(id,ok,now); },
		[](void* c,std::uint64_t channel){ static_cast<ManagerEntropyCapture*>(c)->channelClosed(channel); }}; }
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
