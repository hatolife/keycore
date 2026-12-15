#pragma once
#include "secret_lease.hpp"
#include <keycore/manager_owner_session.hpp>
namespace keycore {
// 保存庫と機密キー機能の鍵を独立管理する。標準FIDO/通常キーからは呼び出さない。
// 単一実行文脈専用。loadは用途分離された鍵の認証付き取得、permitは信頼済みの個別操作許可を検査する。
class ManagerSecretLifecycle {
	ManagerAccess& access_;
	ManagerOwnerSession& session_;
	SecretLease<32> manager_, feature_;
	std::uint64_t managerChannel_=0, featureChannel_=0, managerSerial_=0, managerLease_=0, featureSerial_=0, featureLease_=0;
	std::uint32_t login_=0;
	bool featureEnabled_=false, lockOnClose_=true;
	SecretLeaseLimits managerLimits_{300000,1800000}, featureLimits_{900000,1800000};
	void clearManager(){ manager_.lock(); managerChannel_=0; login_=0; managerLease_=0; }
	void clearFeature(){ feature_.lock(); featureChannel_=0; featureLease_=0; }
public:
	ManagerSecretLifecycle(ManagerAccess& access,ManagerOwnerSession& session):access_(access),session_(session){}
	bool usesOwner(const ManagerAccess& access,const ManagerOwnerSession& owner) const{ return &access_==&access && &session_==&owner; }
	ManagerSecretLifecycle(const ManagerSecretLifecycle&)=delete;
	ManagerSecretLifecycle& operator=(const ManagerSecretLifecycle&)=delete;
	void lockAll(){ clearManager(); clearFeature(); session_.lock(); }
	void lockManager(){ clearManager(); }
	void lockFeature(){ clearFeature(); }
	bool featureConfigured() const{ return featureEnabled_; }
	void logout(){ clearManager(); session_.lock(); if(lockOnClose_){ clearFeature(); } }
	void channelClosed(std::uint64_t channel){
		session_.channelClosed(channel);
		if(channel && channel==managerChannel_){ clearManager(); }
		if(lockOnClose_ && channel && channel==featureChannel_){ clearFeature(); }
	}
	void connectionChanged(){ lockAll(); access_.connectionChanged(); }
	// 信頼済み保護設定からだけ呼ぶ。期限変更で既存の所有者セッションと鍵を失効させる。
	bool configureManager(SecretLeaseLimits limits){
		logout();
		if(!limits.valid() || !session_.configureTimeouts(limits.idle,limits.maximum)){ return false; }
		managerLimits_=limits; return true;
	}
	// 利用者の設定変更を許可された内部処理からだけ呼ぶ。変更時は常に再解除を必要とする。
	bool configureFeature(bool enabled,bool lockOnClose,SecretLeaseLimits limits){
		clearFeature(); featureEnabled_=false;
		if(!limits.valid() || limits.maximum>1800000){ return false; }
		featureEnabled_=enabled; lockOnClose_=lockOnClose; featureLimits_=limits; return true;
	}
	// 入力や通信がない間も本体の周期タスクから呼ぶ。通常キー入力は無操作期限を更新しない。
	void poll(std::uint32_t now){
		const auto id=session_.sessionId(managerChannel_,now);
		if(!id || id!=login_ || !manager_.poll(id,now)){ clearManager(); }
		if(!featureEnabled_ || access_.mode()!=ManagerMode::Secure || !feature_.poll(access_.generation(),now)){ clearFeature(); }
	}
	// 応答配送用の解除世代を返す。確認だけでは鍵の無操作期限を延長しない。
	std::uint64_t managerLease(std::uint64_t channel,std::uint32_t now){ poll(now); if(!channel || channel!=managerChannel_){ return 0; } return managerLease_; }
	// 物理キー選択と配送を同じ用途限定解除に拘束する。確認だけでは期限を延長しない。
	std::uint64_t featureLease(std::uint32_t now){ poll(now); return featureLease_; }
	// 明示解除の許可はログインそのものとは別に確認する。permitは消費済み許可の継続確認とする。
	template<class Clock,class Permit,class Load> bool unlockManager(std::uint64_t channel,Clock now,Permit permit,Load load){
		poll(now()); clearManager(); if(managerSerial_==UINT64_MAX){ return false; } const auto id=session_.sessionId(channel,now());
		auto guard=[&](){ return id && permit() && session_.sessionId(channel,now())==id; };
		if(!manager_.unlock(id,managerLimits_,now,guard,load)){ return false; }
		managerChannel_=channel; login_=id; managerLease_=++managerSerial_; return true;
	}
	template<class Clock,class Permit,class Load> bool unlockFeature(std::uint64_t channel,Clock now,Permit permit,Load load){
		poll(now()); clearFeature(); if(featureSerial_==UINT64_MAX){ return false; } const auto id=session_.sessionId(channel,now()); const auto generation=access_.generation();
		auto guard=[&](){ return featureEnabled_ && id && permit() && access_.generation()==generation && session_.sessionId(channel,now())==id; };
		if(!feature_.unlock(generation,featureLimits_,now,guard,load)){ return false; }
		featureChannel_=channel; featureLease_=++featureSerial_; return true;
	}
	template<class Clock,class Permit,class Use> bool withManagerKey(std::uint64_t channel,Clock now,Permit permit,Use use){
		poll(now()); if(!login_ || channel!=managerChannel_){ return false; }
		auto guard=[&](){ return permit() && session_.sessionId(channel,now())==login_; };
		return manager_.use(login_,now,guard,use);
	}
	// 長い保存操作では不可逆処理の直前にも同じ鍵期限・許可を確認する。guard失効後は鍵を使わず中断する。
	template<class Clock,class Permit,class Use> bool withManagerKeyGuarded(std::uint64_t channel,Clock now,Permit permit,Use use){
		poll(now()); const auto id=login_; if(!id || channel!=managerChannel_){ return false; }
		bool live=true;
		auto guard=[&](){ if(live){ live=permit() && session_.sessionId(channel,now())==id && manager_.poll(id,now()); } return live; };
		return manager_.use(id,now,guard,[&](const SecretBuffer<32>& key){ return use(key,guard); });
	}
	// 解除状態はManagerログインの代替ではない。OTP等の個別出力承認もpermitで確認する。
	template<class Clock,class Permit,class Use> bool withFeatureKey(Clock now,Permit permit,Use use){
		poll(now()); const auto generation=access_.generation();
		auto guard=[&](){ return featureEnabled_ && permit() && access_.mode()==ManagerMode::Secure && access_.generation()==generation; };
		return feature_.use(generation,now,guard,use);
	}
	// 連続HID出力等では各送信直前に期限と操作許可を再確認する。失効後は出力を中断する。
	template<class Clock,class Permit,class Use> bool withFeatureKeyGuarded(Clock now,Permit permit,Use use){
		return withFeatureKeyGuarded(featureLease(now()),now,permit,use);
	}
	// 予約時の解除世代が異なる場合は鍵を借用せず、現在の解除も破棄しない。
	template<class Clock,class Permit,class Use> bool withFeatureKeyGuarded(std::uint64_t expected,Clock now,Permit permit,Use use){
		if(!expected || featureLease(now())!=expected){ return false; }
		const auto generation=access_.generation(); bool live=true;
		auto guard=[&](){ if(live){ live=featureEnabled_ && featureLease_==expected && permit() && featureLease_==expected && access_.mode()==ManagerMode::Secure && access_.generation()==generation && feature_.poll(generation,now()); } return live; };
		const bool ok=feature_.use(generation,now,guard,[&](const SecretBuffer<32>& key){ return use(key,guard); });
		if(!ok){ clearFeature(); } return ok;
	}
};
}
