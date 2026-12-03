#pragma once
#include "manager_credential.hpp"
#include "manager_vault_format.hpp"
#include <keycore/manager_access.hpp>
namespace keycore {
enum class EnrollmentStoreState { Virgin, Occupied, Unavailable };
enum class EnrollmentCommit { Saved, Conflict, Denied, Failed, Uncertain };
enum class EnrollmentState { Idle, AwaitRecoveryDelivery, AwaitRecoveryConfirmation, Confirmed, Saved, Aborted, CommitUncertain };
struct InitialOwnerRecord {
	ManagerCredential credential{};
	VaultSlotsImage keys{};
	ManagerAttemptRecord attempts{}, recoveryAttempts{};
};
// 従来の所有者画像だけの初回登録用。ペア保存では別の明示的な初回準備方針を指定する。
struct ManagerInitialVaultPolicy {
	void clear(){}
	template<class Aead,class Rng,class Guard> bool prepare(InitialOwnerRecord& record,SecretBuffer<32>& token,const VaultBinding& binding,const SecretBuffer<32>& ownerKey,Aead& aead,Rng& rng,Guard guard){
		VaultKeySlots slots;
		return guard() && prepareInitialVault(slots,token,binding,ownerKey,aead,rng) && encodeVaultSlots(record.keys,slots,binding) && guard();
	}
	template<class Store,class Guard> EnrollmentCommit commit(Store& store,const InitialOwnerRecord& record,Guard guard){ return store.commitInitial(record,guard); }
};
// Storeは信頼済みの初期状態を識別し、資格情報・鍵・試行回数を一つの原子的更新で保存する。消失や破損をVirginと扱わない。
// commitInitial(record,guard)はVirginを再検証し、不可逆な書込み直前にguardを検証する。結果不明はUncertainを返す。
// 単一実行文脈専用。時計・接続・物理承認・Store・乱数のコールバックから再入しない。TLSチャネルIDは内部発行値とする。
template<class Store,class Aead,class InitialPolicy=ManagerInitialVaultPolicy> class ManagerEnrollment {
	ManagerAccess& access_;
	Store& store_;
	Aead& aead_;
	const std::uint8_t limit_;
	InitialOwnerRecord candidate_{};
	InitialPolicy policy_;
	SecretBuffer<32> token_;
	EnrollmentState state_=EnrollmentState::Idle;
	std::uint64_t channel_=0;
	std::uint32_t generation_=0, started_=0, last_=0;
	static constexpr std::uint32_t Timeout=120000;
	bool pending() const{ return state_==EnrollmentState::AwaitRecoveryDelivery || state_==EnrollmentState::AwaitRecoveryConfirmation || state_==EnrollmentState::Confirmed; }
	void finish(EnrollmentState state){ token_.clear(); candidate_={}; policy_.clear(); channel_=0; generation_=started_=last_=0; state_=state; }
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
	ManagerEnrollment(ManagerAccess& access,Store& store,Aead& aead,std::uint8_t limit,InitialPolicy policy=InitialPolicy{}):access_(access),store_(store),aead_(aead),limit_(limit),policy_(policy){}
	ManagerEnrollment(const ManagerEnrollment&)=delete;
	ManagerEnrollment& operator=(const ManagerEnrollment&)=delete;
	EnrollmentState state() const{ return state_; }
	void cancel(){ if(pending()){ finish(EnrollmentState::Aborted); } }
	template<class Clock,class Connected> void poll(Clock now,Connected connected){ if(pending() && !live(now,connected)){ finish(EnrollmentState::Aborted); } }
	// 初回登録は個体認証済みHTTPSと新しい物理承認を必要とする。秘密入力は呼出し元が消去する。
	template<class Clock,class Connected,class Rng> bool begin(std::uint64_t channel,ManagerTransport transport,bool physical,Clock now,Connected connected,const std::uint8_t* password,std::size_t size,std::uint32_t iterations,Rng& rng){
		if(pending() || state_==EnrollmentState::Saved || state_==EnrollmentState::CommitUncertain || !limit_ || !channel || !physical || transport!=ManagerTransport::VerifiedHttps || access_.mode()!=ManagerMode::Secure || !access_.generation()){ return false; }
		channel_=channel; generation_=access_.generation(); started_=last_=now();
		if(!live(now,connected) || store_.initialState()!=EnrollmentStoreState::Virgin || !live(now,connected)){ finish(EnrollmentState::Aborted); return false; }
		SecretBuffer<32> ownerKey; VaultBinding binding; binding.generation=1;
		if(!createManagerCredential(candidate_.credential,1,iterations,password,size,[&](std::uint8_t* p,std::size_t n){ return rng(p,n); },&ownerKey) || !live(now,connected) || !rng(binding.vault.data(),binding.vault.size()) || !policy_.prepare(candidate_,token_,binding,ownerKey,aead_,rng,[&](){ return live(now,connected); }) || !live(now,connected)){ finish(EnrollmentState::Aborted); return false; }
		candidate_.attempts={1,1,limit_}; candidate_.recoveryAttempts={1,1,limit_}; state_=EnrollmentState::AwaitRecoveryDelivery; return true;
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
		if(store_.initialState()!=EnrollmentStoreState::Virgin){ finish(EnrollmentState::Aborted); return EnrollmentCommit::Conflict; }
		const auto result=policy_.commit(store_,candidate_,guard);
		// 保存済みなら接続失効後も結果を変更しない。結果不明時は同じインスタンスで再登録しない。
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
