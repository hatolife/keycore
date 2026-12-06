#pragma once
#include <keycore/manager_http_peer.hpp>
#include <keycore/manager_http_slot.hpp>
namespace keycore {
// 単一USB管理リンク・単一実行文脈で使用する。物理リンク変更時はAccessの世代を更新しpollする。
// Host/Originは検証済みの固定設定。connectionは通信層が単調発行するTCP接続番号であり、外部入力ではない。
// close通知は0024が認証・予約・秘密リース等へ配送する。コールバックは再入せず、オブジェクトより長寿命とする。
template<std::size_t Capacity=5120> class ManagerHttpChannel {
	using Closed=void(*)(void*,std::uint64_t);
	ManagerAccess& access_;
	const char* const host_;
	const char* const httpOrigin_;
	const char* const httpsOrigin_;
	const std::size_t maxBody_;
	const bool navigation_;
	const Closed closed_;
	void* const context_;
	ManagerHttpSlot<Capacity> slot_;
	char token_[33]{};
	std::uint64_t connection_=0,lastConnection_=0,channel_=0,serial_=0;
	std::uint32_t generation_=0,opened_=0,activity_=0,last_=0;
	ManagerTransport transport_=ManagerTransport::Http;
	bool clockSeen_=false,opening_=false,taken_=false,retiring_=false;
	void clearRequest(){ slot_.cancel(); connection_=0; opening_=taken_=retiring_=false; }
	void abortRequest(){ if(opening_){ close(); }else{ clearRequest(); } }
	bool allowed(ManagerTransport t) const{
		return (t==ManagerTransport::Http || t==ManagerTransport::VerifiedHttps) && access_.admit(ManagerOperation::PublicInfo,{t,false,false,false,false,access_.generation()});
	}
	template<class Rng> bool newToken(Rng& rng){
		std::uint8_t raw[16]{};
		const bool generated=rng(raw,sizeof(raw)); unsigned nonzero=0;
		for(auto v:raw){ nonzero|=v; }
		if(generated && nonzero){
			static const char hex[]="0123456789abcdef";
			for(std::size_t i=0;i<sizeof(raw);++i){ token_[2*i]=hex[raw[i]>>4]; token_[2*i+1]=hex[raw[i]&15]; }
		}
		volatile std::uint8_t* p=raw; for(std::size_t i=0;i<sizeof(raw);++i){ p[i]=0; }
		return generated && nonzero;
	}
public:
	ManagerHttpChannel(ManagerAccess& access,const char* host,const char* httpOrigin,const char* httpsOrigin,std::size_t maxBody,Closed closed,void* context,bool navigation=false):access_(access),host_(host),httpOrigin_(httpOrigin),httpsOrigin_(httpsOrigin),maxBody_(maxBody),navigation_(navigation),closed_(closed),context_(context){}
	ManagerHttpChannel(const ManagerHttpChannel&)=delete;
	ManagerHttpChannel& operator=(const ManagerHttpChannel&)=delete;
	~ManagerHttpChannel(){ close(); }
	bool usesAccess(const ManagerAccess& access) const{ return &access_==&access; }
	void close(){
		const auto retired=channel_; clearRequest(); channel_=0; generation_=opened_=activity_=0;
		volatile char* p=token_; for(std::size_t i=0;i<sizeof(token_);++i){ p[i]=0; }
		if(retired && closed_){ closed_(context_,retired); }
	}
	bool poll(std::uint32_t now){
		const bool validClock=!clockSeen_ || now-last_<0x80000000u; last_=now; clockSeen_=true;
		if(!validClock){ close(); return false; }
		if(channel_ && (generation_!=access_.generation() || !allowed(transport_) || now-opened_>=1800000u || now-activity_>=300000u)){ close(); }
		if(connection_ && !slot_.poll(access_.generation(),now)){ abortRequest(); }
		return true;
	}
	bool begin(std::uint64_t connection,ManagerTransport transport,bool usbManagement,std::uint32_t now){
		if(!poll(now) || !closed_ || !usbManagement || !allowed(transport) || connection_ || connection<=lastConnection_ || (channel_ && transport_!=transport)){ return false; }
		const char* origin=httpOrigin_; if(transport==ManagerTransport::VerifiedHttps){ origin=httpsOrigin_; }
		if(!slot_.begin(connection,access_.generation(),now,{host_,origin,token_,maxBody_,navigation_ && transport==ManagerTransport::Http && access_.mode()==ManagerMode::Basic})){ return false; }
		connection_=lastConnection_=connection; transport_=transport; return true;
	}
	ManagerHttpResult append(std::uint64_t connection,std::uint32_t now,const char* data,std::size_t size){
		using R=ManagerHttpResult;
		if(!poll(now) || !connection || connection!=connection_){ return R::Forbidden; }
		const auto result=slot_.append(connection,access_.generation(),now,data,size);
		if(result!=R::Ok && result!=R::Incomplete){ abortRequest(); }
		return result;
	}
	// GETの初回応答だけにCSRF値を渡す。POSTではパーサーが照合済みの論理チャネルを返す。
	// RNGは信頼済み暗号乱数源のみを使用する。viewはreleaseRequest/finish/close/pollによる失効まで、csrfはチャネル有効中だけ借用する。
	template<class Rng> bool take(std::uint64_t connection,std::uint32_t now,Rng rng,ManagerHttpRequest& request,ManagerHttpPeer& peer,const char*& csrf){
		request={}; peer={}; csrf=nullptr;
		if(!poll(now) || !connection || connection!=connection_ || taken_){ return false; }
		ManagerHttpRequest candidate;
		if(!slot_.take(connection,access_.generation(),now,candidate)){ return false; }
		if(!candidate.post){
			if(channel_ || serial_==UINT64_MAX || !newToken(rng)){ clearRequest(); return false; }
			channel_=++serial_; generation_=access_.generation(); opened_=activity_=now; opening_=true; csrf=token_;
		}else{
			if(!channel_ || generation_!=access_.generation()){ clearRequest(); return false; }
			activity_=now;
			retiring_=navigation_ && transport_==ManagerTransport::Http && access_.mode()==ManagerMode::Basic && candidate.path.equals("/api/v1/ui-close") && !candidate.body.size;
		}
		taken_=true; request=candidate; peer={channel_,generation_,transport_,true,connection_}; return true;
	}
	// 同じ要求のAPI処理終了直後に本文を消去する。配送完了通知のためtakenは維持する。
	bool releaseRequest(std::uint64_t connection){ return connection && connection==connection_ && taken_ && slot_.release(connection,generation_); }
	// TCP受信中も同じ枠・世代・期限が生存していることを確認する。
	bool connectionValid(std::uint64_t connection,std::uint32_t now){ return poll(now) && connection && connection==connection_; }
	// 応答送信前に同じ受信枠と期限を再検査する。
	bool responseValid(std::uint64_t connection,std::uint32_t now){ return poll(now) && connection && connection==connection_ && taken_; }
	// GETの配送失敗はチャネルごと失効する。通常のTCP終了だけでは論理チャネルを失効させない。
	bool finish(std::uint64_t connection,bool delivered){
		if(!connection || connection!=connection_ || !taken_){ return false; }
		if((opening_ && !delivered) || (retiring_ && delivered)){ close(); }else{ clearRequest(); }
		return true;
	}
	void connectionClosed(std::uint64_t connection){ if(connection && connection==connection_){ abortRequest(); } }
};
}
