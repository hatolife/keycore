#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <mutex>
namespace keycore {
// 暗号処理の実装と主要乱数源はBackendに委譲する。時刻はロック取得後に単調時計から取得する。
template<class Backend,class Lock,class Clock> class DrbgPolicy {
	Backend& backend_;
	Lock& lock_;
	Clock& clock_;
	bool ready_=false, mixed_=false;
	std::uint64_t seeded_=0, lastMix_=0, lastTime_=0;
	unsigned calls_=0;
	bool fault(){ backend_.reset(); ready_=false; mixed_=false; calls_=0; return false; }
	bool reseed(std::uint64_t now){
		if(!backend_.reseed()){ return fault(); }
		seeded_=now; calls_=0; return true;
	}
	bool checkTime(std::uint64_t now){
		if(!ready_){ return false; }
		if(now<lastTime_){ return fault(); }
		lastTime_=now; return true;
	}
	bool generateLocked(std::uint8_t* out,std::size_t size,bool important){
		const auto now=clock_();
		if(!checkTime(now) || ((important || calls_>=maxCalls || now-seeded_>=maxAgeUs) && !reseed(now)) || !backend_.generate(out,size)){ return false; }
		++calls_; return true;
	}
public:
	// 暫定上限。実機の負荷と乱数源の評価後に確定する。
	static constexpr unsigned maxCalls=1024;
	static constexpr std::uint64_t maxAgeUs=300000000, minMixIntervalUs=1000000;
	static constexpr std::size_t maxRequest=256, maxSupplement=64, maxTotalRequest=1024;
	DrbgPolicy(Backend& backend,Lock& lock,Clock& clock):backend_(backend),lock_(lock),clock_(clock){}
	DrbgPolicy(const DrbgPolicy&)=delete;
	DrbgPolicy& operator=(const DrbgPolicy&)=delete;
	// 起動・明示的な復旧専用。主要源からの新規シード以外で復旧しない。
	bool initialize(){
		std::lock_guard<Lock> guard(lock_);
		fault();
		if(!backend_.seed()){ return fault(); }
		seeded_=lastTime_=clock_(); ready_=true; return true;
	}
	bool requestReseed(){
		std::lock_guard<Lock> guard(lock_);
		const auto now=clock_();
		return checkTime(now) && reseed(now);
	}
	bool available(){ std::lock_guard<Lock> guard(lock_); return checkTime(clock_()); }
	// 失敗時に有効な出力範囲をゼロにし、古い状態からの生成を禁止する。
	bool generate(std::uint8_t* out,std::size_t size,bool important=false){
		if(size>maxRequest){ return false; }
		return generateMany(out,size,important);
	}
	// 複数ブロック要求は同じロック内で完了し、途中失敗時は全出力を消去する。
	bool generateMany(std::uint8_t* out,std::size_t size,bool important=false){
		if(!out || !size || size>maxTotalRequest){ return false; }
		std::lock_guard<Lock> guard(lock_);
		for(std::size_t offset=0;offset<size;){
			const std::size_t n=size-offset<maxRequest ? size-offset : maxRequest;
			if(!generateLocked(out+offset,n,important && offset==0)){ std::fill_n(out,size,0); return fault(); }
			offset+=n;
		}
		return true;
	}
	// 補助入力は未信頼。主要源による再シードの期限・回数を変更しない。
	bool supplement(const std::uint8_t* data,std::size_t size){
		if(!data || !size || size>maxSupplement){ return false; }
		std::lock_guard<Lock> guard(lock_);
		const auto now=clock_();
		if(!checkTime(now) || (mixed_ && now-lastMix_<minMixIntervalUs)){ return false; }
		if(!backend_.mix(data,size)){ return fault(); }
		mixed_=true; lastMix_=now; return true;
	}
};
}
