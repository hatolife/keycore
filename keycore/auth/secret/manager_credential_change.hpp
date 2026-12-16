#pragma once
#include "manager_recovery.hpp"
namespace keycore {
// 通常の所有者認証変更。Store・セッション・保存庫は単一実行文脈で排他所有する。
// lockSecretsは解除済み保存庫/機能鍵を消去する信頼済み処理。認証変更中は上位層でも機密機能を停止する。
// 秘密入力・配送バッファの消去は呼出し元の責務。物理承認とTLSチャネルは内部経路だけから受け取る。
template<class Store,class Aead> class ManagerCredentialChange {
	friend class ManagerChangeInput;
	ManagerAccess& access_;
	Store& store_;
	Aead& aead_;
	const std::uint8_t limit_;
	RecoverySnapshot expected_{}, candidate_{};
	ManagerOwnerSession& session_;
	SecretBuffer<32> token_;
	EnrollmentState state_=EnrollmentState::Idle;
	std::uint64_t channel_=0;
	std::uint32_t generation_=0, started_=0, last_=0;
	static constexpr std::uint32_t Timeout=120000;
	bool pending() const{ return state_==EnrollmentState::AwaitRecoveryDelivery || state_==EnrollmentState::AwaitRecoveryConfirmation || state_==EnrollmentState::Confirmed; }
	void finish(EnrollmentState state){ token_.clear(); expected_={}; candidate_={}; channel_=0; generation_=started_=last_=0; state_=state; if(state!=EnrollmentState::CommitUncertain){ session_.resumeRecovery(); } }
	template<class Clock,class Connected> bool live(Clock& now,Connected& connected){
		const auto t=now();
		if(t-last_>=0x80000000u || t-started_>=Timeout || access_.generation()!=generation_ || access_.mode()!=ManagerMode::Secure || !connected(channel_)){ return false; }
		last_=t; return true;
	}
	template<class Clock,class Connected> bool check(std::uint64_t channel,Clock& now,Connected& connected){
		if(!pending()){ return false; }
		if(!live(now,connected)){ finish(EnrollmentState::Aborted); return false; }
		return channel==channel_;
	}
public:
	ManagerCredentialChange(ManagerAccess& access,Store& store,Aead& aead,std::uint8_t limit,ManagerOwnerSession& session):access_(access),store_(store),aead_(aead),limit_(limit),session_(session){}
	~ManagerCredentialChange(){ cancel(); }
	ManagerCredentialChange(const ManagerCredentialChange&)=delete;
	ManagerCredentialChange& operator=(const ManagerCredentialChange&)=delete;
	EnrollmentState state() const{ return state_; }
	void cancel(){ if(pending()){ finish(EnrollmentState::Aborted); } }
	template<class Clock,class Connected> void poll(Clock now,Connected connected){ if(pending() && !live(now,connected)){ finish(EnrollmentState::Aborted); } }
	// 現在の資格情報世代に拘束した再認証を消費し、同じ資格情報で導出した所有者保護鍵を使用する。
	// currentKeyは信頼済み再認証処理から一時的に受け取り、成否に関わらず消去する。
	template<class Clock,class Connected,class Rng,class LockSecrets> bool begin(std::uint64_t channel,ManagerTransport transport,Clock now,Connected connected,SecretBuffer<32>& currentKey,const std::uint8_t* password,std::size_t size,std::uint32_t iterations,Rng& rng,LockSecrets lockSecrets){
		struct ClearKey { SecretBuffer<32>& key; ~ClearKey(){ key.clear(); } } clear{currentKey};
		if(pending() || state_==EnrollmentState::CommitUncertain || !limit_ || !channel || transport!=ManagerTransport::VerifiedHttps || access_.mode()!=ManagerMode::Secure || !access_.generation() || !connected(channel)){ return false; }
		if(!manager_credential_detail::validPassword(password,size) || iterations<ManagerKdfMin || iterations>ManagerKdfMax){ return false; }
		RecoverySnapshot before;
		if(!store_.loadRecovery(before) || !validRecoverySnapshot(before,limit_) || before.binding.generation==0xffffffffu || before.owner.attempts.remaining!=limit_){ return false; }
		if(!connected(channel) || !session_.admit(channel,ManagerOperation::ChangeOwnerAuthentication,before.binding.generation,false,now()) || !session_.suspendRecovery()){ return false; }
		channel_=channel; generation_=access_.generation(); started_=last_=now();
		lockSecrets();
		expected_=before; candidate_.binding=before.binding; ++candidate_.binding.generation;
		const auto next=candidate_.binding.generation;
		VaultKeySlots slots,nextSlots; SecretBuffer<32> dek,ownerKey;
		if(!live(now,connected) || !decodeVaultSlots(slots,before.binding,before.owner.keys.data(),before.owner.keys.size()) || !unwrapVaultKey(dek,slots.owner,before.binding,currentKey,aead_)){ finish(EnrollmentState::Aborted); return false; }
		currentKey.clear();
		if(!live(now,connected) || !createManagerCredential(candidate_.owner.credential,next,iterations,password,size,[&](std::uint8_t* p,std::size_t n){ return rng(p,n); },&ownerKey) || !live(now,connected) || !vault_recovery_detail::prepare(nextSlots,token_,candidate_.binding,ownerKey,dek,nullptr,aead_,rng) || !encodeVaultSlots(candidate_.owner.keys,nextSlots,candidate_.binding) || !live(now,connected)){ finish(EnrollmentState::Aborted); return false; }
		candidate_.owner.attempts={next,1,limit_}; candidate_.owner.recoveryAttempts={next,1,limit_};
		state_=EnrollmentState::AwaitRecoveryDelivery; return true;
	}
	// 復旧キーの配送は同じチャネルで一度だけ許可する。返却バッファの寿命と配送先の保護は上位処理の責務とする。
	template<class Clock,class Connected> bool takeRecovery(std::uint64_t channel,Clock now,Connected connected,SecretBuffer<32>& out){
		out.clear(); if(!check(channel,now,connected) || state_!=EnrollmentState::AwaitRecoveryDelivery){ return false; }
		std::copy_n(token_.data(),token_.size(),out.data()); state_=EnrollmentState::AwaitRecoveryConfirmation; return true;
	}
	// 単なる確認フラグでなく利用者が再入力した復旧キー全体を照合する。誤入力時は候補を破棄する。
	template<class Clock,class Connected> bool confirmRecovery(std::uint64_t channel,Clock now,Connected connected,const std::uint8_t* input,std::size_t size){
		if(!check(channel,now,connected) || state_!=EnrollmentState::AwaitRecoveryConfirmation){ return false; }
		if(!input || size!=token_.size() || mbedtls_ct_memcmp(input,token_.data(),token_.size())!=0){ finish(EnrollmentState::Aborted); return false; }
		token_.clear(); state_=EnrollmentState::Confirmed; return true;
	}
	// 新しい物理承認と接続生存を保存の直前にも検査する。成功後もログインを自動発行しない。
	template<class Clock,class Connected,class Permit> EnrollmentCommit commit(std::uint64_t channel,Clock now,Connected connected,Permit permit){
		if(!check(channel,now,connected) || state_!=EnrollmentState::Confirmed){ return EnrollmentCommit::Denied; }
		auto guard=[&](){ return live(now,connected) && permit() && live(now,connected); };
		if(!guard()){ finish(EnrollmentState::Aborted); return EnrollmentCommit::Denied; }
		session_.lock();
		const auto result=store_.commitChange(expected_,candidate_,guard);
		session_.lock();
		// 保存済みなら接続失効後も結果を変更しない。結果不明時は同じインスタンスで再実行しない。
		switch(result){
		case EnrollmentCommit::Saved: finish(EnrollmentState::Saved); break;
		case EnrollmentCommit::Conflict:
		case EnrollmentCommit::Denied:
		case EnrollmentCommit::Failed: finish(EnrollmentState::Aborted); break;
		default: finish(EnrollmentState::CommitUncertain); return EnrollmentCommit::Uncertain;
		}
		return result;
	}
};
}
