#pragma once
#include <keycore/manager_access.hpp>
namespace keycore {
class ManagerSecretLifecycle;
template<class Store,class Aead> class ManagerRecovery;
template<class Store,class Aead> class ManagerCredentialChange;
// 認証プロバイダーとサーバー内部でのみ使用する単一所有者セッション。番号を外部認証トークンとして使用しない。
class ManagerOwnerSession {
	using Operation=ManagerOperation;
	friend class ManagerSecretLifecycle;
	template<class Store,class Aead> friend class ManagerRecovery;
	template<class Store,class Aead> friend class ManagerCredentialChange;
	ManagerAccess& access_;
	std::uint32_t generation_=0, serial_=0, lastClock_=0, sessionId_=0;
	bool clockSeen_=false, exhausted_=false, recoveryActive_=false;
	std::uint64_t ownerChannel_=0;
	std::uint32_t opened_=0, activity_=0;
	struct Attempt { std::uint32_t id=0, started=0; std::uint64_t channel=0, target=0; Operation op=Operation::OwnerAuthenticate; } attempt_;
	struct Grant { std::uint64_t target=0; Operation op=Operation::OwnerAuthenticate; std::uint32_t created=0,attempt=0; } grant_;
	static constexpr std::uint32_t AuthTimeout=120000, MaxSession=1800000, GrantTimeout=30000;
	std::uint32_t idleTimeout_=300000, maximumTimeout_=MaxSession;
	// 秘密寿命と所有者セッションの期限を同じ保護設定から更新する。
	bool configureTimeouts(std::uint32_t idle,std::uint32_t maximum){
		lock(); if(recoveryActive_ || !idle || idle>maximum || maximum>MaxSession){ return false; }
		idleTimeout_=idle; maximumTimeout_=maximum; return true;
	}
	bool live(std::uint64_t channel) const{ return channel && channel==ownerChannel_; }
	ManagerEvidence evidence(bool owner,bool fresh,bool physical) const{ return {ManagerTransport::VerifiedHttps,owner,fresh,physical,false,generation_}; }
	bool critical(Operation op) const{ return access_.admit(op,evidence(true,true,true)) && !access_.admit(op,evidence(true,false,true)); }
	std::uint32_t next(){
		if(exhausted_){ return 0; }
		if(++serial_==0){ exhausted_=true; lock(); }
		return serial_;
	}
// 復旧・認証変更処理だけが所有者認証を一時停止する。lockや接続変更では停止を解除しない。
	bool suspendRecovery(){ if(recoveryActive_){ return false; } lock(); recoveryActive_=true; return true; }
	void resumeRecovery(){ lock(); recoveryActive_=false; }
public:
	explicit ManagerOwnerSession(ManagerAccess& access):access_(access){}
	ManagerOwnerSession(const ManagerOwnerSession&)=delete;
	ManagerOwnerSession& operator=(const ManagerOwnerSession&)=delete;
	bool usesAccess(const ManagerAccess& access) const{ return &access_==&access; }
	void lock(){ sessionId_=0; ownerChannel_=0; opened_=activity_=0; attempt_={}; grant_={}; }
	// 単調ミリ秒時計を使用し、少なくとも2^31ms未満の間隔で呼び出す。
	void poll(std::uint32_t now){
		if((clockSeen_ && now-lastClock_>=0x80000000u) || generation_!=access_.generation() || access_.mode()!=ManagerMode::Secure){ lock(); }
		lastClock_=now; clockSeen_=true; generation_=access_.generation();
		if(ownerChannel_ && (now-opened_>=maximumTimeout_ || now-activity_>=idleTimeout_)){ lock(); }
		if(attempt_.id && now-attempt_.started>=AuthTimeout){ attempt_={}; }
		if(grant_.target && now-grant_.created>=GrantTimeout){ grant_={}; }
	}
	// channelは信頼されたTLS接続管理層で発行し、再接続時には別の番号を使う。
	std::uint32_t beginLogin(std::uint64_t channel,ManagerTransport transport,std::uint32_t now){
		poll(now);
		if(recoveryActive_ || !channel || transport!=ManagerTransport::VerifiedHttps || !access_.admit(Operation::OwnerAuthenticate,evidence(false,false,false)) || attempt_.id || (ownerChannel_ && !live(channel))){ return 0; }
		lock(); const auto id=next(); if(!id){ return 0; }
		attempt_={id,now,channel,0,Operation::OwnerAuthenticate}; return id;
	}
	// 再認証は操作・対象に拘束する。targetは信頼された内部処理で一意に管理する。
	std::uint32_t beginReauth(std::uint64_t channel,Operation op,std::uint64_t target,std::uint32_t now){
		poll(now);
		if(!live(channel) || !target || !critical(op) || attempt_.id){ return 0; }
		grant_={}; const auto id=next(); if(!id){ return 0; }
		attempt_={id,now,channel,target,op}; return id;
	}
	// 取消された予約に対応する再認証だけを失効させる。別操作・別接続の認証を変更しない。
	void cancelReauth(std::uint64_t channel,Operation op,std::uint64_t target){
		if(!live(channel) || !target){ return; }
		if(attempt_.channel==channel && attempt_.op==op && attempt_.target==target){ attempt_={}; }
		if(grant_.op==op && grant_.target==target){ grant_={}; }
	}
	// 現在の接続と認証試行が一致する場合だけ認証プロバイダーを実行する。
	bool pendingAttempt(std::uint64_t channel,std::uint32_t id,std::uint32_t now){ poll(now); return id && id==attempt_.id && channel==attempt_.channel; }
	bool pendingReauth(std::uint64_t channel,std::uint32_t id,Operation op,std::uint64_t target,std::uint32_t now){ return pendingAttempt(channel,id,now) && live(channel) && target && attempt_.target==target && attempt_.op==op && critical(op); }
	// verifiedは専用PIN等の信頼済み内部プロバイダーの検証結果だけを受け取る。
	bool complete(std::uint64_t channel,std::uint32_t id,bool verified,std::uint32_t now){
		poll(now);
		if(!id || id!=attempt_.id || channel!=attempt_.channel){ return false; }
		const auto attempt=attempt_; attempt_={};
		if(!verified){ return false; }
		if(attempt.op==Operation::OwnerAuthenticate){ sessionId_=id; ownerChannel_=channel; opened_=activity_=now; return true; }
		if(!live(channel) || !critical(attempt.op)){ return false; }
		grant_={attempt.target,attempt.op,now,id}; activity_=now; return true;
	}
	// 認証応答は成立した試行そのものに拘束し、失効・消費済み再認証を配送しない。
	bool authenticationResponseValid(std::uint64_t channel,std::uint32_t id,std::uint32_t now){ poll(now); return live(channel) && id && (id==sessionId_ || (grant_.target && grant_.attempt==id && critical(grant_.op))); }
	bool authenticated(std::uint64_t channel,std::uint32_t now){ poll(now); return live(channel); }
	// 内部鍵保持をログインごとの世代に拘束する。外部へ公開しない。
	std::uint32_t sessionId(std::uint64_t channel,std::uint32_t now){ poll(now); if(!live(channel)){ return 0; } return sessionId_; }
	// 重要操作は一度限り。誤対象・物理承認不足の場合も消費し、自動再試行しない。
	bool admit(std::uint64_t channel,Operation op,std::uint64_t target,bool physical,std::uint32_t now){
		poll(now);
		if(!live(channel) || access_.admit(op,evidence(false,true,true))){ return false; }
		bool fresh=false;
		if(critical(op)){ fresh=target && grant_.target==target && grant_.op==op; grant_={}; }
		if(!access_.admit(op,evidence(true,fresh,physical))){ return false; }
		activity_=now; return true;
	}
	void channelClosed(std::uint64_t channel){ if(live(channel) || (channel && channel==attempt_.channel)){ lock(); } }
};
}
