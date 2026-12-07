#pragma once
#include <cstdint>
#include <limits>
namespace keycore {
// TOTP用の推定UTC時刻。呼出し元は信頼された64bit単調ミリ秒時計を供給する。
class OathClock {
	bool valid_=false, seen_=false;
	std::uint64_t last_=0, base_=0, utc_=0;
	std::uint32_t uncertainty_=0;
public:
	// 暫定上限。実機の発振器精度と同期経路の評価後に見直す。
	static constexpr std::uint64_t MaxAgeMs=86400000, MaxUncertaintyMs=5000, DriftPpm=100;
	void invalidate(){ valid_=false; }
	// 逆行した時計は無効化する。再同期するまでは時刻を返さない。
	bool observe(std::uint64_t now){
		if(seen_ && now<last_){ valid_=false; last_=now; return false; }
		seen_=true; last_=now; return true;
	}
	// 認証と操作対象に拘束された再認証を毎回要求する。証拠は内部の認証層からのみ渡す。
	bool synchronize(std::uint64_t now,std::uint64_t utcMs,std::uint32_t uncertaintyMs,bool authorized,bool freshAuth){
		if(!observe(now) || !authorized || !freshAuth || uncertaintyMs>MaxUncertaintyMs || utcMs>std::numeric_limits<std::uint64_t>::max()-MaxAgeMs){ return false; }
		base_=now; utc_=utcMs; uncertainty_=uncertaintyMs; valid_=true; return true;
	}
	// 有効期限と推定誤差を検査する。失敗時は出力引数を変更しない。
	bool readMilliseconds(std::uint64_t now,std::uint64_t& unixMs,std::uint32_t& uncertaintyMs){
		if(!observe(now) || !valid_){ return false; }
		const auto elapsed=now-base_;
		if(elapsed>=MaxAgeMs){ invalidate(); return false; }
		const auto error=uncertainty_+(elapsed*DriftPpm+999999)/1000000;
		if(error>MaxUncertaintyMs){ invalidate(); return false; }
		unixMs=utc_+elapsed; uncertaintyMs=static_cast<std::uint32_t>(error); return true;
	}
	bool read(std::uint64_t now,std::uint64_t& unixSeconds,std::uint32_t& uncertaintyMs){
		std::uint64_t ms=0;
		if(!readMilliseconds(now,ms,uncertaintyMs)){ return false; }
		unixSeconds=ms/1000; return true;
	}
	// 誤差範囲がコードの更新境界を跨ぐ場合は出力しない。
	bool readCounter(std::uint64_t now,std::uint16_t period,std::uint64_t& counter){
		std::uint64_t ms=0; std::uint32_t error=0;
		if(!period || !readMilliseconds(now,ms,error) || ms<error || ms>std::numeric_limits<std::uint64_t>::max()-error){ return false; }
		const auto span=std::uint64_t(period)*1000;
		if((ms-error)/span!=(ms+error)/span){ return false; }
		counter=ms/span; return true;
	}
};
}
