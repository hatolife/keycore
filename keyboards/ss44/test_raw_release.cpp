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
void testSeparateDebounce(){
	Slave slave; bool raw=false; std::size_t row=0,reads=0;
	auto scan=[&](std::uint32_t now,std::uint32_t delay){ reads=0; slave.scan(now,delay,10,[&](std::size_t r){ row=r; },[&](std::size_t c){ ++reads; return raw && !row && !c; },[](std::size_t){}); CHECK(reads==KeysPerSide); };
	scan(0,1); scan(5,1); scan(10,1); CHECK(slave.rawReleased(10));
	raw=true; scan(11,1); scan(12,1); CHECK(slave.keys()[0] && !slave.rawReleased(12));
	raw=false; scan(13,1); scan(14,1); CHECK(!slave.keys()[0] && !slave.rawReleased(14)); scan(19,1); scan(23,1); CHECK(slave.rawReleased(23));
	// 通常側の長い解放待ちが残る間も証拠を公開しない。
	raw=true; for(unsigned t=24;t<=44;t+=5){ scan(t,20); } CHECK(slave.keys()[0]);
	raw=false; scan(45,20); for(unsigned t=50;t<=60;t+=5){ scan(t,20); } CHECK(slave.keys()[0] && !slave.rawReleased(60));
	scan(65,20); CHECK(!slave.keys()[0] && slave.rawReleased(65));
}
void testSynchronizedDebounce(){
	Slave slave; bool raw=false; std::size_t row=0;
	auto scan=[&](std::uint32_t now){ slave.scan(now,10,[&](std::size_t r){ row=r; },[&](std::size_t c){ return raw && !row && !c; },[](std::size_t){}); };
	SplitMasterPort<22> master(22,5,10,30,0,true); SplitSlavePort<22> port(5); std::vector<std::uint8_t> wire;
	auto write=[&](std::uint8_t b){ wire.push_back(b); return true; }; auto done=[](){ return true; }; auto emit=[](Event){};
	auto exchange=[&](std::uint32_t now,std::uint8_t term){
		CHECK(master.poll(now,term) && master.transmit(write,done,32));
		for(auto b:wire){ port.receive(b,slave.keys(),now,slave.rawReleased(now),[&](std::uint8_t ms,std::uint32_t t){ return slave.configureInputDebounce(ms,t); }); } wire.clear();
		if(!port.transmitting()){ return false; } CHECK(port.transmit(write,done,32));
		for(auto b:wire){ master.receive(b,now+1,emit); } wire.clear(); return true;
	};
	scan(0); scan(5); scan(10); CHECK(exchange(10,2) && slave.inputDebounceMs()==2 && master.remoteRawReleased(11));
	raw=true; scan(12); scan(14); CHECK(slave.keys()[0] && exchange(14,2) && !master.remoteRawReleased(15));
	CHECK(!exchange(16,4) && slave.inputDebounceMs()==2 && !master.remoteRawReleased(16)); master.tick(26,emit);
	raw=false; scan(17); scan(19); scan(24); scan(29); scan(34); scan(37); CHECK(slave.rawReleased(37));
	CHECK(exchange(37,4) && slave.inputDebounceMs()==4 && master.remoteRawReleased(38));
	CHECK(exchange(39,0) && slave.inputDebounceMs()==0 && master.remoteRawReleased(40));
}
int main(){ testSlave(); testSeparateDebounce(); testSynchronizedDebounce(); std::cout<<"SS44 raw release PASS\n"; }
