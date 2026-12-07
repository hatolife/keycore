#include "ctr_drbg_backend.hpp"
#include "drbg_policy.hpp"
#include "experimental_binary_source.hpp"
#include <array>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <mutex>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// 決定論的な試験用Source。暗号用途に使用しない。
struct Source {
	unsigned starts=0, calls=0, sequence=0;
	bool failStart=false, failFill=false;
	std::array<std::size_t,8> sizes{};
	bool start(){ ++starts; sequence=0; return !failStart; }
	bool fill(unsigned char* out,std::size_t size){
		if(calls<sizes.size()){ sizes[calls]=size; }
		++calls;
		for(std::size_t i=0;i<size;++i){ out[i]=static_cast<unsigned char>(++sequence); }
		return !failFill;
	}
};
struct Clock { std::uint64_t now=0; std::uint64_t operator()(){ return now; } };
using Backend=CtrDrbgBackend<Source>;
using Policy=DrbgPolicy<Backend,std::mutex,Clock>;
void testBackend(){
	Source s; Backend b(s); std::mutex lock; Clock clock; Policy p(b,lock,clock);
	std::array<std::uint8_t,32> out{}, first{}, second{}, zero{};
	CHECK(!p.generate(out.data(),out.size()));
	s.failStart=true; CHECK(!p.initialize()); s.failStart=false;
	s.failFill=true; CHECK(!p.initialize()); s.failFill=false; s.calls=0;
	CHECK(p.initialize() && s.calls==2 && s.sizes[0]==32 && s.sizes[1]==16);
	CHECK(p.generate(first.data(),first.size()) && first!=zero);
	CHECK(p.initialize() && p.generate(out.data(),out.size()) && out==first);
	CHECK(p.initialize() && p.supplement(zero.data(),zero.size()) && p.generate(second.data(),second.size()) && first!=second);
	const auto calls=s.calls;
	CHECK(!p.supplement(zero.data(),zero.size()) && s.calls==calls);
	clock.now=Policy::maxAgeUs; CHECK(p.generate(out.data(),out.size()) && s.calls==calls+1);
	s.failFill=true; CHECK(!p.requestReseed()); out.fill(0xff);
	CHECK(!p.generate(out.data(),out.size()) && out==zero && !p.supplement(zero.data(),zero.size()));
	s.failFill=false; CHECK(p.initialize() && p.generate(out.data(),out.size()));
}
// 実収集器と実CTR_DRBGを接続し、entropy/nonce/再シードの途中失敗を検査する。
struct Raw {
	unsigned reads=0, stop=0;
	bool stuck=false;
	bool start(){ reads=0; return true; }
	bool sample(bool& bit){ if(stop && reads>=stop){ return false; } bit=!stuck && (reads%2); ++reads; return true; }
};
void testSourceIntegration(){
	Raw raw; ExperimentalBinarySource<Raw> source(raw); CtrDrbgBackend<decltype(source)> backend(source); std::mutex lock; Clock clock;
	DrbgPolicy<decltype(backend),std::mutex,Clock> policy(backend,lock,clock);
	std::array<std::uint8_t,1026> out{}; std::array<std::uint8_t,64> supplement{};
	auto erased=[&](){ return out.front()==0xff && out.back()==0xff && std::all_of(out.begin()+1,out.end()-1,[](std::uint8_t b){return !b;}); };
	auto rejected=[&](){ out.fill(0xff); CHECK(!policy.generateMany(out.data()+1,1024) && erased() && !policy.available() && !policy.supplement(supplement.data(),supplement.size()) && !policy.requestReseed()); };
	for(unsigned cut:{1u,1023u,1024u,5119u,5120u,9215u}){
		raw.stop=cut; CHECK(!policy.initialize() && raw.reads==cut); rejected();
	}
	raw.stop=0; CHECK(policy.initialize() && raw.reads==9216);
	for(unsigned i=0;i<policy.maxCalls-1;++i){ CHECK(policy.generate(out.data(),1)); }
	CHECK(raw.reads==9216 && policy.supplement(supplement.data(),supplement.size()));
	// 一括要求の最初の256Bは生成済みで、次のブロックの必須再シードが失敗する。
	raw.stop=9216+100; out.fill(0xff); CHECK(!policy.generateMany(out.data()+1,1024) && erased() && raw.reads==raw.stop); rejected();
	raw.stop=0; rejected(); CHECK(policy.initialize() && raw.reads==9216);
	clock.now+=policy.maxAgeUs; raw.stuck=true; out.fill(0xff); CHECK(!policy.generateMany(out.data()+1,1024) && erased()); rejected();
	raw.stuck=false; CHECK(policy.initialize() && policy.generateMany(out.data()+1,1024));
}
int main(){ testSourceIntegration(); testBackend(); std::cout<<"CTR_DRBG backend tests PASS\n"; }
