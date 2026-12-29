#include "../keycore/platform/rp2350/trng.hpp"
#include "ctr_drbg_backend.hpp"
#include "drbg_policy.hpp"
#include <array>
#include <cassert>
#include <cstdio>
#include <mutex>
using namespace keycore;

namespace {
// 読み出し順を検査し、最終ワードでEHRを消費する。試験用の固定データのみ。
struct Registers {
	unsigned rng_version=7, rng_debug_en_input=1, trng_debug_control=14, trng_config=3;
	unsigned sample_cnt1=0, rng_imr=0, rnd_source_enable=0, rng_isr=0, trng_valid=0;
	unsigned resets=0, blocks=0, reads=0, polls=0, failAt=0, error=0;
	enum Fault { None, Stuck, Late, Backwards, Regress, Timeout, Debug, Delay, LostEnable, Repeat, Zero, Ones, NoValid, NoStatus, AfterRead } fault=None;
	struct Reset {
		Registers& r;
		void operator=(unsigned v){ assert(v==1); r.rng_isr=r.trng_valid=0; }
	} trng_sw_reset{*this};
	struct Bits {
		Registers& r;
		void operator=(unsigned v){ assert(v==1 && !r.rnd_source_enable); ++r.resets; r.trng_valid=0; }
	} rst_bits_counter{*this};
	struct Clear {
		Registers& r;
		void operator=(unsigned v){ assert(v==1); r.rng_isr&=~v; }
	} rng_icr{*this};
	struct Data {
		Registers& r;
		std::uint32_t operator[](unsigned i){
			assert(r.trng_valid && r.rnd_source_enable && i==r.reads%6);
			++r.reads;
			if(i==5){
				r.trng_valid=0;
				if(r.fault==AfterRead){ r.rng_isr|=2; }
			}
			if(r.fault==Zero){ return 0; }
			if(r.fault==Ones){ return UINT32_MAX; }
			return (r.blocks-(r.fault==Repeat?1:0))*256+i;
		}
	} ehr_data{*this};
	std::uint64_t tick(){
		if(!rnd_source_enable){ return 100; }
		++polls;
		if(fault==Stuck){ return 100; }
		if(fault==Backwards){ return 99; }
		if(fault==Regress){ return polls==2?120:110; }
		if(fault==Timeout){ return 50100; }
		if(fault==NoValid || fault==NoStatus){
			trng_valid=(fault==NoStatus); rng_isr=(fault==NoValid);
			return 100+polls;
		}
		++blocks; trng_valid=1; rng_isr=1;
		if(blocks==failAt){ rng_isr|=error; }
		if(fault==Debug){ trng_debug_control=2; }
		if(fault==Delay){ sample_cnt1=0; }
		if(fault==LostEnable){ rnd_source_enable=0; }
		return fault==Late?50100:105;
	}
};
struct Clock { Registers& r; std::uint64_t operator()() const{ return r.tick(); } };
using Source=Rp2350Trng<Registers,Clock>;
using Output=std::array<unsigned char,32>;

void collection(){
	Registers r; Source source(r,{r}); Output out{},zero{};
	out.fill(17);
	assert(!source.fill(out.data(),32) && out==zero && !r.blocks);
	assert(source.start() && r.blocks==1 && r.reads==6 && !r.rnd_source_enable);
	assert(!source.fill(nullptr,32) && !source.fill(out.data(),17) && r.blocks==1);
	assert(source.fill(out.data(),32) && r.blocks==3 && r.reads==18 && !r.rnd_source_enable);
	// リトルエンディアンで並べた2ブロックのSHA-256を確認する。
	unsigned char bytes[48]{};
	for(unsigned i=0;i<12;++i){ bytes[4*i]=i%6; bytes[4*i+1]=2+i/6; }
	Output expected{}; assert(!mbedtls_sha256(bytes,sizeof(bytes),expected.data(),0) && out==expected);
	out.fill(42);
	assert(source.fill(out.data(),16) && r.blocks==5 && r.resets==5 && r.reads==30);
	assert(std::all_of(out.begin()+16,out.end(),[](unsigned char v){ return v==42; }));
}

void faults(){
	for(auto fault:{Registers::Stuck,Registers::Late,Registers::Timeout,Registers::Backwards,Registers::Regress,Registers::NoValid,
		Registers::NoStatus,Registers::Debug,Registers::Delay,Registers::LostEnable,Registers::Repeat,
		Registers::Zero,Registers::Ones,Registers::AfterRead}){
		Registers r; Source source(r,{r}); Output out{},zero{};
		assert(source.start()); r.fault=fault; out.fill(17);
		assert(!source.fill(out.data(),32) && out==zero && !r.rnd_source_enable);
		if(fault==Registers::Regress){ assert(r.polls==3); }
		if(fault==Registers::Stuck){ assert(r.polls==Source::maxPolls+1); }
		if(fault==Registers::Late || fault==Registers::Debug){ assert(r.reads==6); }
		r.fault=Registers::None;
		assert(!source.fill(out.data(),32));
		assert(source.start() && source.fill(out.data(),32));
	}
	for(unsigned flag:{1u,2u,4u}){
		Registers r; Source source(r,{r}); r.rng_version&=~flag;
		assert(!source.start() && !r.reads && !r.rnd_source_enable);
	}
	for(unsigned stale:{1u,2u,4u,8u}){
		Registers r; Source source(r,{r}); Output out{};
		assert(source.start()); r.rng_isr=stale;
		assert(!source.fill(out.data(),32) && r.blocks==1);
	}
}

void policy(){
	for(unsigned err:{2u,4u,8u,14u}){
		for(unsigned at=1;at<=7;++at){
			Registers r; r.failAt=at; r.error=err;
			Source source(r,{r}); CtrDrbgBackend<Source> backend(source);
			std::mutex lock;
			auto clock=[]()->std::uint64_t{ return 100; };
			DrbgPolicy<decltype(backend),std::mutex,decltype(clock)> drbg(backend,lock,clock);
			Output out{},zero{}; out.fill(42);
			assert(drbg.initialize()==(at>5));
			if(at>5){ assert(!drbg.generate(out.data(),out.size(),true)); }
			assert(r.blocks==at && r.reads==6*(at-1) && !r.rnd_source_enable);
			assert(!drbg.available() && !drbg.supplement(out.data(),out.size()) && !drbg.requestReseed());
			assert(!drbg.generate(out.data(),out.size()) && out==zero && r.blocks==at);
			assert(drbg.initialize() && drbg.generate(out.data(),out.size(),true) && out!=zero);
		}
	}
}
}
int main(){ collection(); faults(); policy(); std::puts("PASS: RP2350 TRNG and CTR_DRBG"); }
