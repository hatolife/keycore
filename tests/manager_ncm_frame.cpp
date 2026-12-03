#include "manager_ncm_frame.hpp"
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testFrame(){
	ManagerNcmFrame<64> q; std::uint8_t src[65]{}; unsigned calls=0;
	const auto sink=[&](const std::uint8_t* p,std::size_t n){ CHECK(n==64 && p[0]==42 && p[63]==7); ++calls; };
	CHECK(q.receive(1,true,src,64) && !q.drain(1,true,sink));
	CHECK(!q.sync(0,true) && !q.online(0)); CHECK(q.sync(1,true) && q.online(1)); CHECK(!q.sync(1,true));
	for(std::size_t n=0;n<14;++n){ CHECK(q.receive(1,true,src,n)); }
	CHECK(q.receive(1,true,src,65) && q.receive(1,true,nullptr,64) && !q.drain(1,true,sink));
	src[0]=42; src[63]=7; CHECK(q.receive(1,true,src,64)); src[0]=0; CHECK(!q.receive(1,true,src,64));
	CHECK(q.drain(1,true,sink) && calls==1 && !q.drain(1,true,sink));
	src[0]=42; CHECK(q.receive(1,true,src,64)); CHECK(q.sync(2,true) && !q.drain(2,true,sink));
	CHECK(q.receive(1,true,src,64) && !q.drain(2,true,sink)); CHECK(q.receive(2,true,src,64));
	CHECK(q.sync(2,false) && !q.online(2) && !q.drain(2,true,sink)); CHECK(q.sync(2,true));
	CHECK(q.receive(2,true,src,64) && !q.drain(3,true,sink)); CHECK(q.receive(2,true,src,64) && !q.drain(2,false,sink));
	CHECK(q.receive(2,true,src,64) && q.drain(2,true,sink) && calls==2);
}
int main(){ testFrame(); std::cout<<"manager NCM frame tests PASS\n"; }
