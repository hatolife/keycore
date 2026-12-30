#pragma once
#include "vault_owner_record.hpp"

namespace keycore { namespace rp2350 {
// 所有者の認証、変更、復旧を単一のSecureタスクで直列化する。データのログとは別のアンカーを使用する。
// Guardは接続・権限・期限・操作に必要な物理承認を検査する。Confirmは復旧キーの安全な交付と保管確認を行う。
template<class Backend,class Channel,unsigned Slots=2> class VaultOwnerLog {
	using Byte=std::uint8_t;
	using Word=std::uint32_t;
	using Key=SecretBuffer<32>;
	using Record=vault_owner::Record;
	using Image=vault_owner::Image;
	using Anchor=IndependentAnchor<Channel>;
	using Log=ManagerOwnerAnchoredLog<Image{}.size(),256,Backend,DeviceKeys::LogAuth,Anchor,Slots>;
	static_assert(Log::recordBytes()==512,"owner journal geometry");
	DeviceKeys& keys_;
	const AnchorId vault_;
	const Byte limit_;
	const bool configured_;
	Anchor anchor_;
	DeviceKeys::LogAuth auth_;
	Log log_;
	Image latest_{};
	Record state_{};
	bool busy_=false,stopped_=false,uncertain_=false;
	struct Lease {
		VaultOwnerLog& self;
		explicit Lease(VaultOwnerLog& s):self(s){ self.busy_=true; }
		~Lease(){ self.state_={}; self.latest_={}; self.busy_=false; }
	};
	bool allowed() const{ return configured_ && !busy_ && !stopped_ && auth_.bound(); }
	VaultBinding binding(Word generation) const{ return {vault_,generation,VaultUnlock::Owner}; }
	static bool valid(const Byte* input,std::size_t n,Word iterations){
		return manager_credential_detail::validPassword(input,n) && iterations>=ManagerKdfMin && iterations<=ManagerKdfMax;
	}
	template<class Guard> bool current(Guard& guard){
		bool match=false;
		return guard() && log_.matches(&latest_,match)==OwnerLogState::Ready && match && guard();
	}
	// 世代を省略できるのは最新状態の照会だけ。資格情報の世代は認証済み画像から読み戻す。
	template<class Guard> bool load(Word expected,Guard& guard){
		if(!guard() || log_.load(latest_)!=OwnerLogState::Ready){ return false; }
		const auto generation=vault_owner::get32(latest_.data()+8);
		return (!expected || expected==generation) && state_.decode(latest_,binding(generation),limit_) && guard();
	}
	template<class Guard> bool save(const Record& record,Guard& guard,bool initial=false){
		Image image;
		if(!record.encode(image,binding(record.attempts.credentialGeneration),limit_) || !guard()){ return false; }
		const auto written=log_.append(initial?nullptr:&latest_,image,[&](){ return guard(); });
		if(written!=OwnerLogWrite::Saved){
			uncertain_=written==OwnerLogWrite::Uncertain;
			stopped_=uncertain_ || written==OwnerLogWrite::Conflict || written==OwnerLogWrite::Failed;
			return false;
		}
		state_=record; latest_=image;
		return true;
	}
	// ManagerAttemptBudgetだけに予約と成功時の復元を許す。復旧試行の残数には触れない。
	template<class Guard> struct Attempts {
		VaultOwnerLog& log;
		Guard& guard;
		bool load(ManagerAttemptRecord& out){ out=log.state_.attempts; return true; }
		bool replace(const ManagerAttemptRecord& before,const ManagerAttemptRecord& after){
			if(!(before==log.state_.attempts)){ return false; }
			Record next=log.state_;
			next.attempts=after;
			return log.save(next,guard);
		}
	};
	template<class Guard,class Use> bool authenticate(Word generation,const Byte* password,std::size_t size,
			Word commits,Guard& guard,Use& use){
		if(!generation || !manager_credential_detail::validPassword(password,size) || !load(generation,guard) ||
			!anchor_.hasCommitCapacity(commits)){ return false; }
		Attempts<Guard> store{*this,guard};
		ManagerAttemptBudget<Attempts<Guard>> budget(store,limit_);
		return VaultOwner::authenticate(state_.owner,keys_,binding(generation),password,size,budget,
			[&](){ return guard(); },[&](const Key& dek){ return current(guard) && use(dek); });
	}
	template<class Rng,class Guard,class Confirm>
	bool issue(Word generation,const Key& dek,const Key* oldToken,const Byte* password,std::size_t size,Word iterations,
			Rng& rng,Guard& guard,Confirm& confirm){
		Record next;
		auto b=binding(generation);
		next.attempts=next.rescue={generation,1,limit_};
		if(!guard() || !VaultOwner::create(next.owner,keys_,b,iterations,password,size,dek,rng) || !guard()){ return false; }
		Key token,protection;
		VaultMbedTlsAead aead;
		if(!vault_recovery_detail::randomSecret(token,rng) ||
			!mbedtls_ct_memcmp(token.data(),dek.data(),token.size()) ||
			(oldToken && !mbedtls_ct_memcmp(token.data(),oldToken->data(),token.size())) ||
			!deriveRecoveryWrappingKey(token,protection) ||
			!wrapVaultKey(next.recovery,vault_recovery_detail::recoveryBinding(b),protection,dek,aead,rng)){ return false; }
		protection.clear();
		if(!guard() || !auth_.bound() || !confirm(static_cast<const VaultBinding&>(b),static_cast<const Key&>(token))){ return false; }
		token.clear();
		return save(next,guard,generation==1);
	}
public:
	struct Status {
		Word generation=0;
		Byte attempts=0,recovery=0;
	};
	VaultOwnerLog(Backend& flash,Channel& channel,DeviceKeys& keys,const AnchorScope& scope,
			const AnchorId& session,const AnchorId& vault,Byte limit)
		:keys_(keys),vault_(vault),limit_(limit),
			configured_(scope.valid() && scope.purpose==AnchorPurpose::Owner && session!=AnchorId{} && vault!=AnchorId{} && limit),
			anchor_(channel,scope,session),auth_(keys,scope),log_(flash,auth_,anchor_){}
	VaultOwnerLog(const VaultOwnerLog&)=delete;
	VaultOwnerLog& operator=(const VaultOwnerLog&)=delete;
	bool uncertain() const{ return uncertain_; }
	template<class Guard> bool status(Status& out,Guard& guard){
		out={};
		if(!allowed()){ return false; }
		Lease lease(*this);
		if(!load(0,guard) || !current(guard)){ return false; }
		out={state_.attempts.credentialGeneration,state_.attempts.remaining,state_.rescue.remaining};
		return true;
	}
	// 製造状態はログの空判定とは独立して確認する。新規の乱数DEKは次の所有者認証でのみ利用可能。
	template<class Rng,class Guard,class Virgin,class Confirm>
	bool enroll(const Byte* password,std::size_t size,Word iterations,Rng& rng,Guard& guard,Virgin& virgin,Confirm& confirm){
		if(!allowed() || !valid(password,size,iterations)){ return false; }
		Lease lease(*this);
		auto authorized=[&](){ return guard() && virgin(); };
		Key dek;
		return authorized() && log_.load(latest_)==OwnerLogState::Empty && anchor_.hasCommitCapacity(3) &&
			vault_recovery_detail::randomSecret(dek,rng) && issue(1,dek,nullptr,password,size,iterations,rng,authorized,confirm);
	}
	template<class Guard,class Use> bool use(Word generation,const Byte* password,std::size_t size,Guard guard,Use use){
		if(!allowed()){ return false; }
		Lease lease(*this);
		return authenticate(generation,password,size,2,guard,use);
	}
	// 明示的な再認証後、両ラップ・照合値・試行枠を同時に交代する。成功後のセッション失効は呼出し側の責務。
	template<class Rng,class Guard,class Confirm>
	bool change(Word generation,const Byte* before,std::size_t n,const Byte* password,std::size_t size,Word iterations,
			Rng& rng,Guard& guard,Confirm& confirm){
		if(!allowed() || generation==UINT32_MAX || !valid(password,size,iterations)){ return false; }
		Lease lease(*this);
		auto replace=[&](const Key& dek){
			return issue(generation+1,dek,nullptr,password,size,iterations,rng,guard,confirm);
		};
		return authenticate(generation,before,n,3,guard,replace);
	}
	// 独立復旧キーを照合する前に1回分を確定する。新しい鍵の交付失敗や中断でも戻さない。
	template<class Rng,class Guard,class Confirm>
	bool recover(Word generation,const Key& token,const Byte* password,std::size_t size,Word iterations,
			Rng& rng,Guard& guard,Confirm& confirm){
		if(!allowed() || !generation || generation==UINT32_MAX || !valid(password,size,iterations)){ return false; }
		Lease lease(*this);
		if(!load(generation,guard) || !anchor_.hasCommitCapacity(2) || !state_.rescue.remaining ||
			state_.rescue.revision==UINT32_MAX){ return false; }
		Record next=state_;
		++next.rescue.revision;
		--next.rescue.remaining;
		if(!save(next,guard) || !current(guard)){ return false; }
		Key protection,dek;
		VaultMbedTlsAead aead;
		if(!deriveRecoveryWrappingKey(token,protection) ||
			!unwrapVaultKey(dek,state_.recovery,vault_recovery_detail::recoveryBinding(binding(generation)),protection,aead)){ return false; }
		protection.clear();
		return issue(generation+1,dek,&token,password,size,iterations,rng,guard,confirm);
	}
};
}}
