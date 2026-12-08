#include <bus.hpp>
#include <deque>
#include <vector>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Port {
	enum class ReadResult { Empty, Byte, Fault };
	Port* peer=nullptr;
	std::deque<std::uint8_t> rx;
	std::size_t remaining=0;
	bool sending=false, blocked=false, complete=true, fault=false, disconnected=false;
	unsigned starts=0, aborts=0;
	bool beginTx(std::size_t n){ if(blocked || sending || !rx.empty()){ return false; } CHECK(!peer->sending); sending=true; remaining=n; ++starts; return true; }
	bool write(std::uint8_t v){ if(blocked || !sending || !remaining){ return false; } --remaining; if(!disconnected){ peer->rx.push_back(v); } return true; }
	bool drained(){ if(!sending || remaining || !complete){ return false; } sending=false; return true; }
	void abort(){ ++aborts; sending=false; remaining=0; rx.clear(); }
	ReadResult read(std::uint8_t& v){ if(fault){ fault=false; rx.clear(); return ReadResult::Fault; } if(rx.empty()){ return ReadResult::Empty; } v=rx.front(); rx.pop_front(); return ReadResult::Byte; }
};
void testBus(){
	Port a,b; a.peer=&b; b.peer=&a;
	SplitBusMaster<22,Port> master(a,22,12,1,8,22,45,7); SplitBusSlave<22,Port> slave(b,2,10);
	SplitFrame<22>::Keys keys{}; keys[21]=true; std::vector<Event> events; auto emit=[&](Event e){ events.push_back(e); };
	master.step(0,emit); CHECK(a.starts==1); slave.step(0,keys); slave.step(1,keys); CHECK(!b.starts); slave.step(2,keys); CHECK(b.starts==1); master.step(3,emit); CHECK(events.size()==1 && events.back().key==43 && events.back().down);
	master.step(11,emit); CHECK(a.starts==1); master.step(12,emit); CHECK(a.starts==2); keys[21]=false; slave.step(12,keys); slave.step(14,keys); master.step(15,emit); CHECK(events.size()==2 && !events.back().down);
	keys[21]=true; master.step(24,emit); slave.step(24,keys); slave.step(26,keys); master.step(27,emit); CHECK(events.size()==3 && events.back().down);
	a.disconnected=true; for(unsigned i=28;i<=72;++i){ master.step(i,emit); slave.step(i,keys); } CHECK(events.size()==4 && events.back().cancel && !events.back().down);
	a.disconnected=false; a.complete=false; master.step(80,emit); // 前の要求が期限切れになるまで待つ。
	for(unsigned i=81;i<=120;++i){ master.step(i,emit); } CHECK(a.aborts>0); b.rx.clear(); a.complete=true;
	// フレーミング異常後に保留中の返信を送信しない。
	SplitFrame<22> req; const auto w=req.encode(); for(auto v:w){ b.rx.push_back(v); } slave.step(121,keys); const auto starts=b.starts; b.fault=true; slave.step(123,keys); CHECK(b.starts==starts && b.aborts>0);
}
void testDebounceNegotiation(){
	Port a,b; a.peer=&b; b.peer=&a;
	SplitBusMaster<22,Port> master(a,22,12,1,8,22,45,7,true,true); SplitBusSlave<22,Port> slave(b,2,10);
	SplitFrame<22>::Keys keys{}; std::vector<Event> events; std::uint8_t desired=0,configured=0; bool allow=true;
	auto emit=[&](Event e){ events.push_back(e); };
	auto configure=[&](std::uint8_t ms,std::uint32_t){ if(ms!=configured && !allow){ return false; } configured=ms; return true; };
	unsigned t=0;
	auto cycle=[&](){ master.step(t,emit,desired); slave.step(t,keys,!keys[21],configure); ++t; };
	auto ready=[&](){ for(unsigned i=0;i<100;++i){ cycle(); if(master.remoteRawReleased(t,desired)){ return true; } } return false; };
	CHECK(ready() && configured==0); desired=5; allow=false; CHECK(!master.remoteRawReleased(t,desired));
	for(unsigned i=0;i<60;++i){ cycle(); CHECK(!master.remoteRawReleased(t,desired)); } CHECK(!configured);
	allow=true; CHECK(ready() && configured==5);
	keys[21]=true; for(unsigned i=0;i<30;++i){ cycle(); } CHECK(!events.empty() && events.back().down && !master.remoteRawReleased(t,desired));
	keys[21]=false; CHECK(ready()); desired=0; CHECK(!master.remoteRawReleased(t,desired)); CHECK(ready() && configured==0);
	// 通信断とSlave再起動を挟んでも、次の有効な要求で希望値を再設定する。
	desired=7; CHECK(ready() && configured==7); a.disconnected=b.disconnected=true;
	for(unsigned i=0;i<100;++i){ cycle(); } CHECK(!master.remoteRawReleased(t,desired));
	configured=0; a.disconnected=b.disconnected=false; CHECK(ready() && configured==7);
}
int main(){ testBus(); testDebounceNegotiation(); std::cout<<"split bus tests PASS\n"; }
