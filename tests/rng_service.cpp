#include "rng_service.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iostream>
#include <thread>
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testService(){
	std::array<std::uint8_t,1024> first{}, second{}, zero{};
	first.fill(0xff); CHECK(keycore_rng_fill(first.data(),first.size())!=0 && first==zero);
	CHECK(keycore_rng_available()!=0 && keycore_rng_initialize()==0 && keycore_rng_available()==0);
	CHECK(keycore_rng_fill(first.data(),first.size())==0 && first!=zero);
	CHECK(keycore_rng_fill(second.data(),second.size())==0 && second!=zero && first!=second);
	CHECK(keycore_rng_reseed()==0 && keycore_rng_supplement(zero.data(),64)==0);
	CHECK(keycore_rng_supplement(zero.data(),64)!=0 && keycore_rng_supplement(zero.data(),65)!=0);
	CHECK(keycore_rng_fill(nullptr,1)!=0 && keycore_rng_fill(first.data(),1025)!=0);
	auto run=[](){ std::array<std::uint8_t,1024> out{}; for(unsigned i=0;i<64;++i){ CHECK(keycore_rng_fill(out.data(),out.size())==0); } };
	std::thread a(run),b(run); a.join(); b.join();
}
int main(){ testService(); std::cout<<"RNG service tests PASS\n"; }
