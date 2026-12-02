#pragma once
#include <mbedtls/sha256.h>
#include <mbedtls/platform_util.h>
#include <cstdint>
#include <cstddef>
#include <limits>
namespace keycore {
// 明示的な収集モードでのみ使用する。出力は乱数ではなくDRBGへの補助入力とする。
class TimingEntropy {
	mbedtls_sha256_context hash_;
	std::uint64_t last_=0;
	std::uint32_t intervals_=0;
	bool active_=false, first_=true;
public:
	TimingEntropy(){ mbedtls_sha256_init(&hash_); }
	TimingEntropy(const TimingEntropy&)=delete;
	TimingEntropy& operator=(const TimingEntropy&)=delete;
	~TimingEntropy(){ cancel(); }
	void cancel(){ mbedtls_sha256_free(&hash_); mbedtls_sha256_init(&hash_); last_=0; intervals_=0; active_=false; first_=true; }
	bool active() const{ return active_; }
	std::uint32_t intervals() const{ return intervals_; }
	bool start(){
		cancel();
		static constexpr unsigned char domain[]="KeyCore/timing-entropy/v1";
		if(mbedtls_sha256_starts(&hash_,0)!=0 || mbedtls_sha256_update(&hash_,domain,sizeof(domain)-1)!=0){ cancel(); return false; }
		active_=true; return true;
	}
	// キーIDや文字は取得せず、物理エッジの間隔だけを混合する。入力元の信頼性は呼び出し側で保証する。
	bool physicalEdge(std::uint64_t now){
		if(!active_){ return false; }
		if(first_){ last_=now; first_=false; return true; }
		if(now==last_){ return false; }
		if(now<last_ || intervals_==std::numeric_limits<std::uint32_t>::max()){ cancel(); return false; }
		const auto delta=now-last_; std::uint8_t bytes[8];
		for(unsigned i=0;i<8;++i){ bytes[i]=static_cast<std::uint8_t>(delta>>(8*i)); }
		const auto result=mbedtls_sha256_update(&hash_,bytes,sizeof(bytes)); mbedtls_platform_zeroize(bytes,sizeof(bytes));
		if(result!=0){ cancel(); return false; }
		last_=now; ++intervals_; return true;
	}
	// sinkはファームウェア内の暗号学的生成器だけに接続し、管理HID等へ転送しない。
	template<class Sink> bool finish(Sink sink){
		if(!active_ || !intervals_){ cancel(); return false; }
		std::uint8_t digest[32]{};
		const auto result=mbedtls_sha256_finish(&hash_,digest); cancel();
		bool ok=false; if(result==0){ ok=sink(digest,sizeof(digest)); }
		mbedtls_platform_zeroize(digest,sizeof(digest)); return ok;
	}
};
}
