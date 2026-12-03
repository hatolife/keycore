#include "runtime.hpp"
#include <transport.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testSlave(){
	Slave slave; bool raw[Rows][Cols]{}; std::size_t row=0;
	auto scan=[&](std::uint32_t now){ slave.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return raw[row][c]; },[](std::size_t){}); };
	Frame req,reply; req.version=2;
	CHECK(!slave.rawReleased(0)); scan(0); scan(5); CHECK(slave.rawReleased(5)); CHECK(slave.respond(req,reply,5) && reply.rawReleased);
	CHECK(slave.respond(req,reply) && !reply.rawReleased); req.version=1; CHECK(slave.respond(req,reply,5) && !reply.rawReleased); req.version=2;
	raw[0][0]=true; scan(6); CHECK(!slave.keys()[0] && !slave.rawReleased(6)); CHECK(slave.respond(req,reply,6) && !reply.rawReleased);
	scan(11); CHECK(slave.keys()[0] && !slave.rawReleased(11)); raw[0][0]=false; scan(12); scan(17); CHECK(!slave.rawReleased(17)); scan(22); CHECK(slave.rawReleased(22));
	CHECK(!slave.rawReleased(28)); scan(28); CHECK(!slave.rawReleased(28)); scan(33); CHECK(slave.rawReleased(33));
	raw[3][5]=true; scan(34); CHECK(slave.rawReleased(34));
	SplitMasterPort<22> master(22,5,10,30,0,true); SplitSlavePort<22> port(5); std::vector<std::uint8_t> wire;
	auto write=[&](std::uint8_t b){ wire.push_back(b); return true; }; auto done=[](){ return true; }; auto emit=[](Event){};
	auto exchange=[&](std::uint32_t now){ CHECK(master.poll(now) && master.transmit(write,done,32)); for(auto b:wire){ port.receive(b,slave.keys(),now,slave.rawReleased(now)); } wire.clear(); CHECK(port.transmit(write,done,32)); for(auto b:wire){ master.receive(b,now+1,emit); } wire.clear(); };
	exchange(34); CHECK(master.remoteRawReleased(35)); raw[0][1]=true; scan(36); exchange(36); CHECK(master.remoteReleased(37) && !master.remoteRawReleased(37));
}
int main(){ testSlave(); std::cout<<"SS44 raw release PASS\n"; }
