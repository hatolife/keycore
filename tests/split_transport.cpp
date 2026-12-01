#include <transport.hpp>
#include <vector>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Frame=SplitFrame<22>;
void testExchange(){
	SplitMasterPort<22> master(22,5,12,30); SplitSlavePort<22> slave(5);
	Frame::Keys keys{}; keys[21]=true;
	std::vector<Event> events; auto emit=[&](Event e){ events.push_back(e); };
	std::vector<std::uint8_t> wire; bool drained=false, ready=false;
	auto write=[&](std::uint8_t v){ if(!ready){ return false; } wire.push_back(v); return true; };
	auto done=[&](){ return drained; };
	CHECK(master.poll(0)); CHECK(!master.poll(0)); CHECK(!master.transmit(write,done,15)); CHECK(wire.empty()); ready=true;
	CHECK(!master.transmit(write,done,3)); CHECK(wire.size()==3); CHECK(!master.transmit(write,done,15)); CHECK(wire.size()==15 && master.transmitting());
	CHECK(!master.receive('K',1,emit)); drained=true; CHECK(master.transmit(write,done,0)); CHECK(!master.transmitting());
	for(std::size_t i=0;i<wire.size();++i){ CHECK(slave.receive(wire[i],keys,1)==(i+1==wire.size())); }
	CHECK(slave.transmitting()); CHECK(!slave.receive('K',keys,1)); wire.clear(); keys[21]=false; drained=false;
	CHECK(!slave.transmit(write,done,15)); CHECK(wire.size()==15 && slave.transmitting()); drained=true; CHECK(slave.transmit(write,done,0));
	for(std::size_t i=0;i<wire.size();++i){ CHECK(master.receive(wire[i],3,emit)==(i+1==wire.size())); }
	CHECK(events.size()==1 && events[0].key==43 && events[0].down);
	for(auto v:wire){ CHECK(!master.receive(v,4,emit)); }
	CHECK(master.poll(4)); CHECK(!master.tick(8,emit)); CHECK(master.tick(9,emit)); CHECK(!master.transmitting()); for(auto v:wire){ CHECK(!master.receive(v,10,emit)); } CHECK(master.poll(10));
	CHECK(master.tick(33,emit)); CHECK(events.size()==2 && events.back().cancel && !events.back().down);
	// 不正フレームと中途フレームはリセット後の応答へ影響しない。
	Frame req; req.sequence=99; auto frame=req.encode(); frame[0]^=1;
	for(auto v:frame){ CHECK(!slave.receive(v,keys,34)); }
	frame=req.encode(); for(std::size_t i=0;i<7;++i){ CHECK(!slave.receive(frame[i],keys,35)); } slave.reset();
	for(std::size_t i=0;i<frame.size();++i){ CHECK(slave.receive(frame[i],keys,35)==(i+1==frame.size())); }
	CHECK(!slave.tick(39)); CHECK(slave.tick(40)); CHECK(!slave.transmitting());
}
int main(){ testExchange(); std::cout<<"split transport tests PASS\n"; }
