#include <bus.hpp>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using State=SplitReleaseState;
using Frame=SplitFrame<22>;
struct Port {
	enum class ReadResult { Empty, Byte, Fault };
	std::vector<std::uint8_t> tx,rx;
	std::size_t index=0;
	bool fault=false,allow=true,done=true;
	bool beginTx(std::size_t){ tx.clear(); return allow; }
	bool write(std::uint8_t b){ tx.push_back(b); return true; }
	bool drained(){ return done; }
	void abort(){ tx.clear(); }
	ReadResult read(std::uint8_t& b){ if(fault){ fault=false; return ReadResult::Fault; } if(index==rx.size()){ return ReadResult::Empty; } b=rx[index++]; return ReadResult::Byte; }
	void push(std::uint8_t b){ rx.push_back(b); }
	Frame reply(bool released){ Frame req; Frame::Wire wire{}; CHECK(tx.size()==wire.size()); for(std::size_t i=0;i<wire.size();++i){ wire[i]=tx[i]; } CHECK(Frame::decode(wire,req)); req.kind=SplitKind::State; req.rawReleased=released; return req; }
	void push(const Frame& f){ for(auto b:f.encode()){ push(b); } }
};
void testBus(){
	Port p; SplitBusMaster<22,Port> bus(p,22,12,2,8,24,60,0,true); const auto emit=[](Event){};
	const auto step=[&](std::uint32_t t){ bus.step(t,emit); return bus.remoteRawState(t); };
	CHECK(step(100)==State::Unavailable); p.push(p.reply(true)); CHECK(step(104)==State::Released && bus.remoteRawReleased(104));
	CHECK(step(112)==State::Waiting && !bus.remoteRawReleased(112)); auto frame=p.reply(true); const auto wire=frame.encode();
	for(std::size_t i=0;i<wire.size();++i){ p.push(wire[i]); CHECK(step(113+i/4)==(i+1==wire.size()?State::Released:State::Waiting)); }
	CHECK(step(124)==State::Waiting); p.push(p.reply(false)); CHECK(step(128)==State::Unavailable && bus.remoteRawActive(128));
	CHECK(step(136)==State::Unavailable); p.push(p.reply(true)); CHECK(step(140)==State::Released);
	CHECK(step(148)==State::Waiting); p.push(0); CHECK(step(149)==State::Unavailable); p.push(p.reply(true)); CHECK(step(150)==State::Unavailable && bus.remoteRawReleased(150));
	CHECK(step(160)==State::Unavailable); p.push(p.reply(true)); CHECK(step(164)==State::Released);
	CHECK(step(172)==State::Waiting); auto bad=p.reply(true).encode(); bad.back()^=1; for(auto b:bad){ p.push(b); } CHECK(step(175)==State::Unavailable); p.push(p.reply(true)); CHECK(step(176)==State::Unavailable);
	CHECK(step(184)==State::Unavailable); p.push(p.reply(true)); CHECK(step(188)==State::Released);
	CHECK(step(196)==State::Waiting); CHECK(bus.remoteRawState(220)==State::Unavailable); CHECK(step(220)==State::Unavailable); p.push(p.reply(true)); CHECK(step(224)==State::Released);
	CHECK(step(232)==State::Waiting); p.fault=true; CHECK(step(233)==State::Unavailable);
	CHECK(step(244)==State::Unavailable); p.push(p.reply(true)); CHECK(step(248)==State::Released); p.done=false;
	CHECK(step(256)==State::Waiting); CHECK(bus.remoteRawState(264)==State::Unavailable); CHECK(step(264)==State::Unavailable);
}
void testWrap(){
	SplitMaster<22> master(22,24,60,0,true); Frame frame; const auto emit=[](Event){};
	CHECK(master.poll(0xfffffff0u,frame)); frame.kind=SplitKind::State; frame.rawReleased=true; CHECK(master.receive(frame,0xfffffff4u,emit));
	CHECK(master.remoteRawState(0xfffffff8u)==State::Released); CHECK(master.poll(0xfffffffcu,frame)); CHECK(master.remoteRawState(3)==State::Waiting);
	CHECK(master.remoteRawState(20)==State::Unavailable); master.cancelPoll(); CHECK(master.remoteRawState(21)==State::Unavailable);
	SplitMaster<22> legacy(22,24,60); CHECK(legacy.poll(100,frame)); frame.kind=SplitKind::State; CHECK(legacy.receive(frame,104,emit)); CHECK(legacy.remoteRawState(104)==State::Unavailable);
}
int main(){ testBus(); testWrap(); std::cout<<"split raw evidence PASS\n"; }
