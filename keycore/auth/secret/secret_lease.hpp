#pragma once
#include "secret_buffer.hpp"
#include <algorithm>
namespace keycore {
// 期限付きの用途別秘密保持。単一実行文脈専用とし、コールバックの再入とポインタ保持を禁止する。
struct SecretLeaseLimits {
	std::uint32_t idle=0, maximum=0;
	bool valid() const{ return idle && idle<=maximum && maximum<0x80000000u; }
};
template<std::size_t N> class SecretLease {
	SecretBuffer<N> key_;
	SecretLeaseLimits limits_{};
	std::uint32_t generation_=0, opened_=0, activity_=0, last_=0;
	bool active_=false;
	struct FailureGuard { SecretLease& lease; bool ok=false; ~FailureGuard(){ if(!ok){ lease.lock(); } } };
public:
	SecretLease()=default;
	SecretLease(const SecretLease&)=delete;
	SecretLease& operator=(const SecretLease&)=delete;
	void lock(){ key_.clear(); active_=false; generation_=opened_=activity_=last_=0; limits_={}; }
	// generationは信頼済みの接続・認証世代を用いる。時刻は単調ミリ秒時計とする。
	bool poll(std::uint32_t generation,std::uint32_t now){
		if(!active_){ return false; }
		if(generation!=generation_ || now-last_>=0x80000000u || now-opened_>=limits_.maximum || now-activity_>=limits_.idle){ lock(); return false; }
		last_=now; return true;
	}
	// 明示解除のみ。取得元の秘密は呼出し元が消去する。guardは解除許可・世代・接続の生存を検査する。
	template<class Clock,class Guard,class Load> bool unlock(std::uint32_t generation,SecretLeaseLimits limits,Clock now,Guard guard,Load load){
		lock(); if(!generation || !limits.valid() || !guard()){ return false; }
		const auto started=now(); SecretBuffer<N> candidate;
		if(!load(candidate) || !guard()){ return false; }
		const auto ended=now();
		if(ended-started>=limits.idle || ended-started>=limits.maximum){ return false; }
		std::copy_n(candidate.data(),N,key_.data()); generation_=generation; opened_=started; activity_=last_=ended; limits_=limits; active_=true; return true;
	}
	// 実際の機密操作だけで無操作期限を更新する。失敗や例外では保持鍵も破棄する。
	// 出力や副作用の確定前にも上位処理で許可を再確認する。事後判定は実行済みの副作用を取り消さない。
	template<class Clock,class Guard,class Use> bool use(std::uint32_t generation,Clock now,Guard guard,Use useKey){
		if(!poll(generation,now())){ return false; }
		FailureGuard cleanup{*this};
		if(!guard() || !poll(generation,now()) || !useKey(static_cast<const SecretBuffer<N>&>(key_)) || !guard() || !poll(generation,now())){ return false; }
		activity_=last_; cleanup.ok=true; return true;
	}
};
}
