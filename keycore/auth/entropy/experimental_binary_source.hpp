#pragma once
#include "raw_bit_health.hpp"
#include "../secret/secret_buffer.hpp"
#include <mbedtls/sha256.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
namespace keycore {
// 評価用の生ビット収集器。しきい値・サンプル数は暫定で、製品のエントロピー保証ではない。
template<class Raw> class ExperimentalBinarySource {
	Raw& raw_;
	RawBitHealth<32,512,384,2> health_;
	bool active_=false;
	bool sample(bool& bit){
		if(!active_ || !raw_.sample(bit) || !health_.observe(bit)){ active_=false; return false; }
		return true;
	}
public:
	explicit ExperimentalBinarySource(Raw& raw):raw_(raw){}
	bool start(){
		health_.reset(); active_=raw_.start();
		bool bit=false;
		for(unsigned i=0;i<1024;++i){ if(!sample(bit)){ return false; } }
		return health_.ready();
	}
	// 各要求で4096個の新しい生サンプルをSHA256に入力する。追加入力は混ぜない。
	bool fill(unsigned char* output,std::size_t size){
		if(!output || (size!=16 && size!=32)){ return false; }
		if(!active_ || !health_.ready()){ mbedtls_platform_zeroize(output,size); return false; }
		SecretBuffer<512> packed; SecretBuffer<32> digest;
		for(std::size_t i=0;i<packed.size();++i){
			for(unsigned j=0;j<8;++j){ bool bit=false; if(!sample(bit)){ mbedtls_platform_zeroize(output,size); return false; } packed.data()[i]=static_cast<std::uint8_t>((packed.data()[i]<<1)|static_cast<unsigned>(bit)); }
		}
		if(mbedtls_sha256(packed.data(),packed.size(),digest.data(),0)!=0){ active_=false; mbedtls_platform_zeroize(output,size); return false; }
		std::copy_n(digest.data(),size,output); return true;
	}
};
}
