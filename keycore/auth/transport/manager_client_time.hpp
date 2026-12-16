#pragma once
#include <cstdint>
namespace keycore {
// Paired/Secure評価用の短命な時刻証拠。信頼した本体Portが供給する世代・UTC秒と
// 64bit単調ミリ秒をTLS自身の時計と照合する。HTTP本文やPCの申告時刻では開始しない。
// 発行者の認証・電源断をまたぐ巻戻し防止は外部の保護基盤の責務。
class ManagerClientTime {
	std::uint64_t start_=0,reference_=0,lastTick_=0,lastUtc_=0;
	std::uint32_t seen_=0,active_=0,duration_=0;
public:
	ManagerClientTime()=default;
	ManagerClientTime(const ManagerClientTime&)=delete;
	ManagerClientTime& operator=(const ManagerClientTime&)=delete;
	void revoke(){ active_=0; }
	// 1秒未満の量子化に伴う差だけを許容。開始時に有効期限を固定し、読取りで延長しない。
	bool bind(std::uint32_t revision,std::uint64_t verifiedUtc,std::uint32_t seconds,std::uint64_t tick,std::uint64_t tlsUtc){
		revoke();
		if(!revision || revision<=seen_ || !verifiedUtc || verifiedUtc<lastUtc_ || !seconds || seconds>300 ||
			verifiedUtc>UINT64_MAX-seconds || tick<lastTick_ || tlsUtc<verifiedUtc || tlsUtc-verifiedUtc>1 || tlsUtc>=verifiedUtc+seconds){ return false; }
		seen_=active_=revision; duration_=seconds; reference_=verifiedUtc;
		start_=lastTick_=tick; lastUtc_=tlsUtc; return true;
	}
	std::uint32_t current(std::uint32_t revision,std::uint64_t tick,std::uint64_t tlsUtc){
		if(!active_ || active_!=revision || tick<lastTick_ || tlsUtc<lastUtc_ || tlsUtc>=reference_+duration_ ||
			tick-start_>=1000u*duration_){
			revoke(); return 0;
		}
		const auto expected=reference_+(tick-start_)/1000u;
		if(tlsUtc<expected || tlsUtc-expected>1){ revoke(); return 0; }
		lastTick_=tick; lastUtc_=tlsUtc; return active_;
	}
};
}
