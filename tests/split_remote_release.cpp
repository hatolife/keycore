#include <transport.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testMaster(){
	SplitMaster<22> master(22,10,30,0xfffffffeu); SplitFrame<22> req,res; auto emit=[](Event){};
	res.kind=SplitKind::State;
	auto poll=[&](std::uint32_t t){ CHECK(master.poll(t,req) && !master.remoteReleased(t)); res.sequence=req.sequence; };
	CHECK(!master.remoteReleased(0));
	poll(0xfffffff0u); CHECK(master.receive(res,0xfffffff2u,emit)); CHECK(master.remoteReleased(0xfffffff2u) && master.remoteReleased(0xfu));
	CHECK(!master.remoteReleased(0x10u)); master.tick(0x10u,emit); CHECK(!master.remoteReleased(0x10u));
	poll(0x11u); res.keys[0]=true; CHECK(master.receive(res,0x12u,emit)); CHECK(!master.remoteReleased(0x12u));
	poll(0x13u); res.keys[0]=false; CHECK(master.receive(res,0x14u,emit)); CHECK(master.remoteReleased(0x14u));
	master.cancelPoll(); CHECK(!master.remoteReleased(0x15u));
	poll(0x16u); CHECK(master.receive(res,0x17u,emit)); CHECK(!master.receive(res,0x18u,emit)); CHECK(!master.remoteReleased(0x18u));
	poll(0x19u); CHECK(!master.receive(res,0x23u,emit)); CHECK(!master.remoteReleased(0x23u));
	poll(0x24u); CHECK(master.receive(res,0x25u,emit)); poll(0x26u); master.tick(0x30u,emit); CHECK(!master.remoteReleased(0x30u));
}
void testPort(){
	SplitMasterPort<22> port(22,5,10,30); SplitFrame<22> reply; reply.kind=SplitKind::State; reply.sequence=1;
	auto emit=[](Event){};
	CHECK(!port.remoteReleased(0)); CHECK(port.poll(0)); CHECK(port.transmit([](std::uint8_t){ return true; },[]{ return true; },32));
	for(auto byte:reply.encode()){ port.receive(byte,1,emit); }
	CHECK(port.remoteReleased(1)); CHECK(!port.receive('X',2,emit) && !port.remoteReleased(2));
	CHECK(port.poll(3)); CHECK(port.transmit([](std::uint8_t){ return true; },[]{ return true; },32)); ++reply.sequence;
	for(auto byte:reply.encode()){ port.receive(byte,4,emit); }
	CHECK(port.remoteReleased(4)); port.reset(); CHECK(!port.remoteReleased(4));
}
int main(){ testMaster(); testPort(); std::cout<<"split remote release PASS\n"; }
