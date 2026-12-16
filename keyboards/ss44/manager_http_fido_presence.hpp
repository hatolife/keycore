#pragma once
#include "manager_fido_presence.hpp"
#include <keycore/manager_http_router.hpp>
namespace ss44 {
// 評価用ルート。製品では信頼済み保護保存・起動復元を接続するまで登録しない。
// PortはSecure信頼条件、外側タスクの時刻・入力停止証拠を供給する。
template<class Port> class ManagerHttpFidoPresence {
	using S=keycore::ManagerHttpStatus;
	using Peer=keycore::ManagerHttpPeer;
	using T=keycore::ManagerTransport;
	using Reply=std::uint8_t;
	static constexpr Reply Read=1, Prepare=2, Auth=3, Queue=4, Cancel=5;
	keycore::ManagerAccess& access_;
	keycore::ManagerOwnerSession& owner_;
	ManagerFidoPresence& service_;
	Port& port_;
	Peer response_{},queued_{};
	std::uint32_t session_=0,started_=0,attempt_=0,queuedSession_=0;
	std::uint64_t target_=0,queuedTarget_=0;
	Reply reply_=0;
	bool denied_=false;
	static std::uint64_t read(const char* p){ std::uint64_t v=0; for(unsigned i=0;i<8;++i){ v|=std::uint64_t(static_cast<unsigned char>(p[i]))<<(8*i); } return v; }
	static void put(std::uint8_t* out,std::uint64_t v,unsigned n){ for(unsigned i=0;i<n;++i){ out[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
	bool allowed(const Peer& p){ return service_.usesOwner(access_,owner_) && port_.secureReady() && p.channel && p.connection && p.usbManagement && p.transport==T::VerifiedHttps && access_.mode()==keycore::ManagerMode::Secure && p.generation==access_.generation(); }
	bool same(const Peer& p) const{ return p.connection && p.connection==response_.connection && p.channel==response_.channel && p.generation==response_.generation && p.transport==response_.transport && p.usbManagement==response_.usbManagement; }
	void clear(){ response_={}; session_=started_=attempt_=0; target_=0; reply_=0; denied_=false; }
	void clearQueue(){ queued_={}; queuedTarget_=0; queuedSession_=0; }
	template<class Apply> bool advanceWith(Apply apply){
		const auto now=port_.clock(); service_.poll(now);
		if(!queuedTarget_){ return false; }
		const auto p=queued_; const auto id=queuedTarget_; const auto session=queuedSession_; clearQueue();
		if(!allowed(p) || owner_.sessionId(p.channel,now)!=session){ service_.cancelFor(p.channel,id,p.transport,now); return false; }
		return apply(p,id,now);
	}
public:
	ManagerHttpFidoPresence(keycore::ManagerAccess& access,keycore::ManagerOwnerSession& owner,ManagerFidoPresence& service,Port& port):access_(access),owner_(owner),service_(service),port_(port){}
	ManagerHttpFidoPresence(const ManagerHttpFidoPresence&)=delete;
	ManagerHttpFidoPresence& operator=(const ManagerHttpFidoPresence&)=delete;
	static bool matches(const keycore::ManagerHttpRequest& r){ return r.post && (r.path.equals("/api/v1/fido-presence-read") || r.path.equals("/api/v1/fido-presence-prepare") || r.path.equals("/api/v1/fido-presence-auth-begin") || r.path.equals("/api/v1/fido-presence-commit") || r.path.equals("/api/v1/fido-presence-cancel")); }
	bool permit(const Peer& p,std::uint32_t now){
		if(!same(p) || denied_){ return false; }
		if(!allowed(p) || now-started_>=5000u || owner_.sessionId(p.channel,now)!=session_ || (target_ && reply_!=Cancel && !service_.validFor(p.channel,target_,p.transport,now)) || (reply_==Auth && !owner_.pendingReauth(p.channel,attempt_,keycore::ManagerOperation::ChangeProtectedSetting,target_,now)) || (reply_==Queue && !service_.queuedFor(p.channel,target_,p.transport,now))){ denied_=true; return false; }
		return true;
	}
	S dispatch(const keycore::ManagerHttpRequest& r,const Peer& p,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& written){
		written=0; if(!matches(r)){ return S::NotFound; }
		if(!allowed(p)){ return S::Denied; }
		if(response_.connection || queuedTarget_){ return S::Busy; }
		const auto session=owner_.sessionId(p.channel,now); if(!session){ return S::Denied; }
		if(r.path.equals("/api/v1/fido-presence-read")){
			FidoPresenceRecord image{};
			if(r.body.size || !out || cap<image.size()){ return S::Invalid; }
			if(!service_.readRecord(image)){ return S::Failed; }
			std::memcpy(out,image.data(),image.size()); written=image.size(); reply_=Read;
		}else if(r.path.equals("/api/v1/fido-presence-prepare")){
			if(!r.body.data || r.body.size!=FidoPresenceRecord{}.size() || !out || cap<8){ return S::Invalid; }
			target_=service_.prepareRecord(p.channel,p.transport,reinterpret_cast<const std::uint8_t*>(r.body.data),r.body.size,now); if(!target_){ return S::Denied; }
			put(out,target_,8); written=8; reply_=Prepare;
		}else{
			if(!r.body.data || r.body.size!=8){ return S::Invalid; }
			const auto id=read(r.body.data); if(!id){ return S::Invalid; }
			if(r.path.equals("/api/v1/fido-presence-auth-begin")){
				if(!out || cap<4){ return S::Invalid; }
				attempt_=service_.beginReauth(p.channel,id,p.transport,now); if(!attempt_){ return S::Denied; }
				put(out,attempt_,4); written=4; reply_=Auth;
			}else if(r.path.equals("/api/v1/fido-presence-commit")){
				if(!out || cap<1){ return S::Invalid; }
				if(!service_.queueCommit(p.channel,id,p.transport,now,true,port_.idle(now))){ return S::Denied; }
				// 1は確定受付だけを表す。適用・永続化の成功ではない。
				out[0]=1; written=1; reply_=Queue;
			}else{ if(!service_.cancelFor(p.channel,id,p.transport,now)){ return S::Denied; } reply_=Cancel; }
			target_=id;
		}
		response_=p; session_=session; started_=now; return S::Ok;
	}
	void responseComplete(std::uint64_t connection,bool delivered,std::uint32_t now){
		if(!connection || connection!=response_.connection){ return; }
		const bool ok=delivered && permit(response_,now);
		if(ok && reply_==Queue){ queued_=response_; queuedTarget_=target_; queuedSession_=session_; }
		else if(!ok && target_ && reply_!=Cancel){ service_.cancelFor(response_.channel,target_,response_.transport,now); }
		clear();
	}
	// TCP配送完了後の外側タスクでのみ適用する。再入場してreadで結果を照合する。
	bool advance(){ return advanceWith([&](const Peer& p,std::uint64_t id,std::uint32_t now){ return service_.advanceCommit(p.channel,id,p.transport,now,port_.idle(now)); }); }
	// 保存中もSecureの信頼条件と入力停止を再検査する。RAM評価の代用は行わない。
	template<class Store,class Keys,class Stop> bool advanceProtected(Store& store,Keys keys,Stop stop){
		return advanceWith([&](const Peer& p,std::uint64_t id,std::uint32_t){
			return service_.advanceProtectedCommit(p.channel,id,p.transport,store,[&](){ return port_.clock(); },[&](std::uint32_t now){ return allowed(p) && port_.idle(now); },keys,stop);
		});
	}
	void channelClosed(std::uint64_t channel){
		if(!channel){ return; }
		if(response_.channel==channel){ clear(); }
		if(queued_.channel==channel){ clearQueue(); }
		service_.channelClosed(channel);
	}
	keycore::ManagerHttpRoute route(){
		return {this,matches,
			[](void* p,const keycore::ManagerHttpRequest& r,const Peer& peer,std::uint32_t now,std::uint8_t* out,std::size_t cap,std::size_t& n){ return static_cast<ManagerHttpFidoPresence*>(p)->dispatch(r,peer,now,out,cap,n); },
			[](void* p,const Peer& peer,std::uint32_t now){ return static_cast<ManagerHttpFidoPresence*>(p)->permit(peer,now); },
			[](void* p,std::uint64_t id,bool delivered,std::uint32_t now){ static_cast<ManagerHttpFidoPresence*>(p)->responseComplete(id,delivered,now); },
			[](void* p,std::uint64_t channel){ static_cast<ManagerHttpFidoPresence*>(p)->channelClosed(channel); }};
	}
};
}
