#pragma once
#include "../../auth/secret/secret_buffer.hpp"
#include <mbedtls/sha256.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace keycore {
// RP2350 Datasheet 12.12。専用TRNGを共通DRBGのロック内だけで使用する。
// 収集間隔、待ち時間、必要ブロック数は実機評価前の暫定値。
template<class Registers,class Clock> class Rp2350Trng {
	Registers& hw_;
	Clock clock_;
	SecretBuffer<32> previous_;
	bool active_=false;
	static constexpr std::uint32_t valid=1, errors=14, sampleClocks=100;
	static constexpr std::size_t blockBytes=24;
	bool configured() const{
		return (hw_.rng_version&7u)==7u && !(hw_.rng_debug_en_input&1u) &&
			!(hw_.trng_debug_control&14u) && !(hw_.trng_config&3u) &&
			hw_.sample_cnt1==sampleClocks && (hw_.rng_imr&15u)==15u;
	}
	bool collect(std::uint8_t* block){
		// 以前の完了フラグや検査失敗を新しい成功に読み替えない。
		if(!configured() || (hw_.rnd_source_enable&1u) || (hw_.rng_isr&(valid|errors)) || (hw_.trng_valid&valid)){ return false; }
		// EHR_DATA[5]の直後に始まった次の収集から端数ビットを持ち越さない。
		hw_.rst_bits_counter=1;
		const auto start=clock_();
		auto last=start;
		hw_.rnd_source_enable=1;
		bool ready=false;
		// 単調時計が進まない場合も停止する。
		for(unsigned i=0;i<maxPolls;++i){
			const auto now=clock_();
			const auto status=hw_.rng_isr;
			if(now<last || now-start>=timeoutUs || (status&errors)){ break; }
			last=now;
			if((status&valid) && (hw_.trng_valid&valid)){
				ready=configured() && (hw_.rnd_source_enable&1u);
				break;
			}
		}
		if(ready){
			// EHR_DATA[5]が全結果を消去するため、最後に一度だけ読む。
			for(unsigned i=0;i<6;++i){
				const std::uint32_t word=hw_.ehr_data[i];
				for(unsigned j=0;j<4;++j){ block[4*i+j]=static_cast<std::uint8_t>(word>>(8*j)); }
			}
		}
		hw_.rnd_source_enable=0;
		hw_.rng_icr=valid;
		return ready && configured() && !(hw_.rnd_source_enable&1u) && !(hw_.rng_isr&(valid|errors));
	}
	bool sample(std::uint8_t* block){
		if(!collect(block)){ return false; }
		SecretBuffer<32> digest;
		if(mbedtls_sha256(block,blockBytes,digest.data(),0)!=0){ return false; }
		// 起動時のブロックは捨て、連続する同一ブロックと全ビット固定を拒否する。
		unsigned diff=0, ones=0, zeros=0;
		for(std::size_t i=0;i<blockBytes;++i){ ones|=block[i]; zeros|=block[i]^0xffu; }
		for(std::size_t i=0;i<digest.size();++i){ diff|=previous_.data()[i]^digest.data()[i]; }
		if(!ones || !zeros || (active_ && !diff)){ return false; }
		std::copy_n(digest.data(),digest.size(),previous_.data());
		return true;
	}
	void stop(){ hw_.rnd_source_enable=0; previous_.clear(); active_=false; }
public:
	static constexpr unsigned maxPolls=500000;
	static constexpr std::uint64_t timeoutUs=50000;
	Rp2350Trng(Registers& hw,Clock clock):hw_(hw),clock_(clock){}
	bool start(){
		stop();
		hw_.trng_sw_reset=1;
		// ソフトリセット直後は同じレジスタの読出し2回分を待つ。
		(void)hw_.trng_sw_reset;
		(void)hw_.trng_sw_reset;
		hw_.rng_imr=15;
		hw_.rng_debug_en_input=0;
		hw_.trng_debug_control=0;
		hw_.trng_config=0;
		hw_.sample_cnt1=sampleClocks;
		hw_.rng_icr=valid;
		SecretBuffer<blockBytes> discard;
		active_=sample(discard.data());
		if(!active_){ stop(); }
		return active_;
	}
	bool fill(unsigned char* output,std::size_t size){
		if(!output || (size!=16 && size!=32)){ return false; }
		mbedtls_platform_zeroize(output,size);
		SecretBuffer<2*blockBytes> blocks;
		SecretBuffer<32> digest;
		if(!active_ || !sample(blocks.data()) || !sample(blocks.data()+blockBytes) ||
			mbedtls_sha256(blocks.data(),blocks.size(),digest.data(),0)!=0){
			stop(); return false;
		}
		std::copy_n(digest.data(),size,output);
		return true;
	}
};
}
