#pragma once
#include "manager_http_recovery.hpp"
#include "manager_credential_auth.hpp"
#include "manager_credential_change.hpp"
namespace keycore {
// この型は通常変更専用。正しい旧パスフレーズの検証を復旧キーの使用と混合しない。
// VerifiedHttpsの同一セッション・実行時の世代・書込み排他下でのみ認証と再ラップを一続きに行う。
class ManagerChangeInput {
	SecretBuffer<ManagerPasswordMax> current_;
	std::size_t size_=0;
	std::uint32_t owner_=0;
public:
	static constexpr bool Change=true;
	template<class Store,class Aead> bool current(ManagerCredentialChange<Store,Aead>& change,std::uint64_t channel,std::uint32_t now) const{
		return owner_ && change.session_.sessionId(channel,now)==owner_;
	}
	void clear(){ current_.clear(); size_=0; owner_=0; }
	template<class Store,class Aead> bool bind(ManagerCredentialChange<Store,Aead>& change,ManagerAccess& access,ManagerWriteCoordinator& coordinator,ManagerSecretLifecycle& secrets,Store& store,std::uint64_t channel,std::uint32_t now){
		if(&change.access_!=&access || &change.store_!=&store || !change.session_.usesAccess(access) ||
			!coordinator.usesOwner(access,change.session_) || !secrets.usesOwner(access,change.session_)){ return false; }
		owner_=change.session_.sessionId(channel,now); return owner_!=0;
	}
	// 旧パスフレーズ長1バイト、旧、新。長さはUTF-8のバイト単位。
	std::size_t stage(const std::uint8_t* p,std::size_t n){
		if(!p || !n || !owner_){ return 0; }
		const std::size_t length=p[0];
		if(length<ManagerPasswordMin || length>ManagerPasswordMax ||
			n<1+length+ManagerPasswordMin || n>1+length+ManagerPasswordMax){ return 0; }
		if(n==1+2*length && mbedtls_ct_memcmp(p+1,p+1+length,length)==0){ return 0; }
		size_=length; std::copy_n(p+1,size_,current_.data()); return 1+length;
	}
	template<class Store,class Aead,class Clock,class Connected,class Rng>
	bool begin(ManagerCredentialChange<Store,Aead>& change,std::uint64_t channel,Clock now,Connected connected,const std::uint8_t* password,std::size_t size,std::uint32_t iterations,Rng& rng,ManagerSecretLifecycle& secrets){
		auto& session=change.session_;
		if(!size_ || !owner_ || !connected(channel) || session.sessionId(channel,now())!=owner_){ return false; }
		RecoverySnapshot snapshot;
		if(!change.store_.loadRecovery(snapshot) || !validRecoverySnapshot(snapshot,change.limit_) || !connected(channel)){ session.lock(); return false; }
		const auto id=session.beginReauth(channel,ManagerOperation::ChangeOwnerAuthentication,snapshot.binding.generation,now());
		if(!id){ session.lock(); return false; }
		// 既に復旧用書込みチケットを占有。通常の試行制限・永続消費と同じ関数を使い、秘密を呼出し側へ返さない。
		ManagerAttemptBudget<Store> budget(change.store_,change.limit_);
		SecretBuffer<32> wrapping;
		const auto result=authenticateManagerCredential(session,budget,channel,id,now,connected,snapshot.owner.credential,current_.data(),size_,&wrapping);
		current_.clear(); size_=0;
		if(result!=ManagerAttemptResult::Accepted || !connected(channel) || session.sessionId(channel,now())!=owner_){ session.lock(); return false; }
		if(!change.begin(channel,ManagerTransport::VerifiedHttps,now,connected,wrapping,password,size,iterations,rng,[&](){ secrets.lockAll(); })){
			session.lock(); return false;
		}
		return true;
	}
};
template<class Store,class Aead,class Port>
using ManagerHttpCredentialChange=ManagerHttpRecovery<ManagerCredentialChange<Store,Aead>,Store,Port,ManagerChangeInput>;
}
