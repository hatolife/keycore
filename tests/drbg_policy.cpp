#include "drbg_policy.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <thread>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct FakeBackend {
	unsigned seeds=0, reseeds=0, generates=0, mixes=0;
	bool failSeed=false, failReseed=false, failGenerate=false, failMix=false, live=false;
	void reset(){ live=false; }
	bool seed(){ ++seeds; live=!failSeed; return live; }
	bool reseed(){ CHECK(live); ++reseeds; return !failReseed; }
	bool generate(std::uint8_t* out,std::size_t n){ CHECK(live); ++generates; std::fill_n(out,n,0xab); return !failGenerate; }
	bool mix(const std::uint8_t*,std::size_t){ CHECK(live); ++mixes; return !failMix; }
};
struct Clock { std::uint64_t now=0; std::uint64_t operator()(){ return now; } };
using Policy=DrbgPolicy<FakeBackend,std::mutex,Clock>;
void testPolicy(){
	FakeBackend b; std::mutex lock; Clock clock; Policy p(b,lock,clock); std::array<std::uint8_t,256> out{}, data{};
	auto generate=[&](){ return p.generate(out.data(),out.size()); };
	auto mix=[&](){ return p.supplement(data.data(),64); };
	CHECK(!generate() && !mix() && !p.requestReseed());
	b.failSeed=true; CHECK(!p.initialize() && !generate()); b.failSeed=false; CHECK(p.initialize());
	CHECK(!p.generate(nullptr,1) && !p.generate(out.data(),0) && !p.generate(out.data(),257));
	CHECK(!p.supplement(nullptr,1) && !p.supplement(data.data(),0) && !p.supplement(data.data(),65));
	CHECK(mix() && !mix() && b.mixes==1);
	for(unsigned i=0;i<Policy::maxCalls;++i){ CHECK(generate()); }
	CHECK(b.reseeds==0); clock.now=Policy::minMixIntervalUs; CHECK(mix()); CHECK(generate() && b.reseeds==1);
	clock.now+=Policy::maxAgeUs; CHECK(mix() && generate() && b.reseeds==2);
	CHECK(p.generate(out.data(),1,true) && b.reseeds==3); CHECK(p.requestReseed() && b.reseeds==4);
	b.failReseed=true; CHECK(!p.generate(out.data(),out.size(),true) && !b.live); CHECK(std::all_of(out.begin(),out.end(),[](auto n){ return n==0; }));
	CHECK(!mix() && !generate() && !p.requestReseed()); b.failReseed=false; CHECK(p.initialize());
	b.failGenerate=true; CHECK(!generate() && !b.live && out[0]==0 && out.back()==0); b.failGenerate=false; CHECK(p.initialize());
	b.failMix=true; CHECK(!mix() && !generate() && !b.live); b.failMix=false; CHECK(p.initialize());
	--clock.now; CHECK(!generate() && !b.live); CHECK(p.initialize() && generate());
}
void testConcurrent(){
	FakeBackend b; std::mutex lock; Clock clock; Policy p(b,lock,clock); CHECK(p.initialize());
	auto worker=[&](){ std::array<std::uint8_t,32> out{}; for(unsigned i=0;i<600;++i){ CHECK(p.generate(out.data(),out.size())); } };
	std::thread first(worker), second(worker); first.join(); second.join(); CHECK(b.generates==1200 && b.reseeds==1);
}
int main(){ testPolicy(); testConcurrent(); std::cout<<"drbg policy tests PASS\n"; }
