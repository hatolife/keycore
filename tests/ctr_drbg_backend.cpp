#include "ctr_drbg_backend.hpp"
#include "drbg_policy.hpp"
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
int main(){ testBackend(); std::cout<<"CTR_DRBG backend tests PASS\n"; }
