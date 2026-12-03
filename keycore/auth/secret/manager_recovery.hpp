#pragma once
#include "manager_enrollment.hpp"
#include <keycore/manager_owner_session.hpp>
namespace keycore {
// bindingは信頼済み保存層が独立して検証した最新保存庫IDと世代を持つ。
struct RecoverySnapshot {
	VaultBinding binding{};
	InitialOwnerRecord owner{};
};
inline bool validRecoverySnapshot(const RecoverySnapshot& r,std::uint8_t limit){
	const auto g=r.binding.generation;
	VaultKeySlots slots;
	return limit && r.binding.purpose==VaultUnlock::Owner && manager_credential_detail::valid(r.owner.credential) && r.owner.credential.generation==g && r.owner.attempts.credentialGeneration==g && r.owner.attempts.revision && r.owner.attempts.remaining<=limit && r.owner.recoveryAttempts.credentialGeneration==g && r.owner.recoveryAttempts.revision && r.owner.recoveryAttempts.remaining<=limit && decodeVaultSlots(slots,r.binding,r.owner.keys.data(),r.owner.keys.size());
}
// StoreはloadRecoveryで検証済み最新レコードのみを返す。reserveRecoveryとcommitRecoveryは全レコードの比較交換を原子的に行う。
// 両書込みは不可逆処理直前にguardを検査し、結果不明をUncertainとして返す。古いレコードへ戻さない。
// 所有者ログインはセッション側で停止する。上位の排他制御で保存庫利用・資格情報更新を禁止し、解除済み秘密も消去する。
// 単一実行文脈・非再入。物理承認、TLSチャネル、時計、乱数は信頼された内部経路から受け取る。
template<class Store,class Aead> class ManagerRecovery {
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
	ManagerRecovery(ManagerAccess& access,Store& store,Aead& aead,std::uint8_t limit,ManagerOwnerSession& session):access_(access),store_(store),aead_(aead),limit_(limit),session_(session){}
	~ManagerRecovery(){ cancel(); }
	ManagerRecovery(const ManagerRecovery&)=delete;
	ManagerRecovery& operator=(const ManagerRecovery&)=delete;
	EnrollmentState state() const{ return state_; }
	void cancel(){ if(pending()){ finish(EnrollmentState::Aborted); } }
	template<class Clock,class Connected> void poll(Clock now,Connected connected){ if(pending() && !live(now,connected)){ finish(EnrollmentState::Aborted); } }
	// 独立復旧キーの照合前に永続試行数を消費する。所有者認証の残数には依存しない。
	template<class Clock,class Connected,class Rng> bool begin(std::uint64_t channel,ManagerTransport transport,bool physical,Clock now,Connected connected,const SecretBuffer<32>& previous,const std::uint8_t* password,std::size_t size,std::uint32_t iterations,Rng& rng){
		if(pending() || state_==EnrollmentState::CommitUncertain || !limit_ || !channel || !physical || transport!=ManagerTransport::VerifiedHttps || access_.mode()!=ManagerMode::Secure || !access_.generation()){ return false; }
		if(!manager_credential_detail::validPassword(password,size) || iterations<ManagerKdfMin || iterations>ManagerKdfMax){ return false; }
		if(!session_.suspendRecovery()){ return false; }
		channel_=channel; generation_=access_.generation(); started_=last_=now();
		RecoverySnapshot before;
		if(!live(now,connected) || !store_.loadRecovery(before) || !validRecoverySnapshot(before,limit_) || !before.owner.recoveryAttempts.remaining || before.owner.recoveryAttempts.revision==0xffffffffu || before.binding.generation==0xffffffffu){ finish(EnrollmentState::Aborted); return false; }
		expected_=before; --expected_.owner.recoveryAttempts.remaining; ++expected_.owner.recoveryAttempts.revision;
		auto guard=[&](){ return live(now,connected); };
		if(!guard()){ finish(EnrollmentState::Aborted); return false; }
		const auto reserved=store_.reserveRecovery(before,expected_,guard);
		if(reserved==EnrollmentCommit::Uncertain){ finish(EnrollmentState::CommitUncertain); return false; }
		if(reserved!=EnrollmentCommit::Saved){ finish(EnrollmentState::Aborted); return false; }
		VaultKeySlots slots,nextSlots; SecretBuffer<32> ownerKey;
		candidate_.binding=expected_.binding; ++candidate_.binding.generation;
		const auto next=candidate_.binding.generation;
		if(!guard() || !decodeVaultSlots(slots,expected_.binding,expected_.owner.keys.data(),expected_.owner.keys.size()) || !createManagerCredential(candidate_.owner.credential,next,iterations,password,size,[&](std::uint8_t* p,std::size_t n){ return rng(p,n); },&ownerKey) || !guard() || !prepareVaultRecovery(nextSlots,token_,slots,expected_.binding,previous,ownerKey,aead_,rng) || !encodeVaultSlots(candidate_.owner.keys,nextSlots,candidate_.binding) || !guard()){ finish(EnrollmentState::Aborted); return false; }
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
		const auto result=store_.commitRecovery(expected_,candidate_,guard);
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
