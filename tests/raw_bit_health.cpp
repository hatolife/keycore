#include "raw_bit_health.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Health=RawBitHealth<8,16,12,2>;
void testStartup(){
	Health h;
	for(unsigned i=0;i<31;++i){ CHECK(h.observe(i%2) && !h.ready()); }
	CHECK(h.observe(true) && h.ready());
	for(unsigned i=0;i<64;++i){ CHECK(h.observe(i%2) && h.ready()); }
	// 周期的な入力も検査を通過するため、この試験を安全性の根拠にしない。
	h.reset(); CHECK(!h.ready() && !h.failed());
}
void testFault(){
	for(bool bit:{false,true}){
		Health h;
		for(unsigned i=0;i<7;++i){ CHECK(h.observe(bit)); }
		CHECK(!h.observe(bit) && h.failed() && !h.ready()); CHECK(!h.observe(!bit));
		h.reset();
		for(unsigned i=0;i<16;++i){ CHECK(h.observe(i%2)); }
		for(unsigned i=0;i<15;++i){ CHECK(h.observe(i%5==0? !bit:bit)); }
		CHECK(!h.observe(bit) && h.failed());
	}
}
// 実評価しきい値で、比例検査の等号と窓をまたぐ連続検査を確認する。
void testEvaluationThresholds(){
	using Evaluation=RawBitHealth<32,512,384,2>;
	for(bool value:{false,true}){
		Evaluation h;
		for(unsigned i=0;i<1024;++i){ CHECK(h.observe(i%4==3?!value:value)); }
		CHECK(h.ready());
		for(unsigned i=0;i<511;++i){ CHECK(h.observe(i%4==3 && i!=3?!value:value)); }
		CHECK(!h.observe(!value) && h.failed() && !h.ready());
		// 窓境界の前後で32連続になるようにする。
		h.reset();
		for(unsigned i=0;i<496;++i){ CHECK(h.observe(i%2==0?value:!value)); }
		for(unsigned i=0;i<31;++i){ CHECK(h.observe(value)); }
		CHECK(!h.observe(value) && h.failed());
	}
}
int main(){ testEvaluationThresholds(); testStartup(); testFault(); std::cout<<"raw bit health tests PASS\n"; }
