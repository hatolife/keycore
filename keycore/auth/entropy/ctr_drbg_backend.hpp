#pragma once
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/platform_util.h>
#include <cstddef>
#include <cstdint>
namespace keycore {
// Sourceは評価済み主要源のstart()/fill()を提供する。補助入力は主要源に渡さない。
// 全操作をDrbgPolicyの同一ロックで保護する。製品での利用には別途主要源の評価が必要。
template<class Source> class CtrDrbgBackend {
	static_assert(MBEDTLS_CTR_DRBG_KEYSIZE==32,"AES-256 CTR_DRBG required");
	static_assert(MBEDTLS_CTR_DRBG_MAX_REQUEST>=256,"CTR_DRBG request too small");
	static_assert(MBEDTLS_CTR_DRBG_MAX_SEED_INPUT>=64,"CTR_DRBG additional input too small");
	Source& source_;
	mbedtls_ctr_drbg_context context_;
	bool ready_=false;
	static int entropy(void* self,unsigned char* output,std::size_t size){
		auto& source=static_cast<CtrDrbgBackend*>(self)->source_;
		if(source.fill(output,size)){ return 0; }
		mbedtls_platform_zeroize(output,size);
		return MBEDTLS_ERR_CTR_DRBG_ENTROPY_SOURCE_FAILED;
	}
public:
	explicit CtrDrbgBackend(Source& source):source_(source){ mbedtls_ctr_drbg_init(&context_); }
	CtrDrbgBackend(const CtrDrbgBackend&)=delete;
	CtrDrbgBackend& operator=(const CtrDrbgBackend&)=delete;
	~CtrDrbgBackend(){ mbedtls_ctr_drbg_free(&context_); }
	void reset(){ mbedtls_ctr_drbg_free(&context_); mbedtls_ctr_drbg_init(&context_); ready_=false; }
	bool seed(){
		reset();
		if(!source_.start()){ return false; }
		// 32バイトのエントロピーと16バイトの独立したnonceを主要源に要求する。
		static constexpr unsigned char domain[]="KeyCore/CTR-DRBG/v1";
		mbedtls_ctr_drbg_set_entropy_len(&context_,32);
		if(mbedtls_ctr_drbg_set_nonce_len(&context_,16)!=0 || mbedtls_ctr_drbg_seed(&context_,entropy,this,domain,sizeof(domain)-1)!=0){ reset(); return false; }
		// 共通制御の上限1024回と、ライブラリ側の独立した上限を揃える。
		mbedtls_ctr_drbg_set_reseed_interval(&context_,1025);
		ready_=true; return true;
	}
	bool reseed(){
		if(!ready_){ return false; }
		if(mbedtls_ctr_drbg_reseed(&context_,nullptr,0)!=0){ reset(); return false; }
		return true;
	}
	bool generate(std::uint8_t* output,std::size_t size){
		if(!output || !size || size>256){ return false; }
		if(!ready_ || mbedtls_ctr_drbg_random(&context_,output,size)!=0){ mbedtls_platform_zeroize(output,size); reset(); return false; }
		return true;
	}
	// 標準APIで内部状態を更新するだけで、主要源の再シード回数を更新しない。
	bool mix(const std::uint8_t* data,std::size_t size){
		if(!ready_ || !data || !size || size>64){ return false; }
		if(mbedtls_ctr_drbg_update(&context_,data,size)!=0){ reset(); return false; }
		return true;
	}
};
}
