#include "../keycore/platform/rp2350/se050_t1.hpp"
#include <cassert>
#include <cstdio>
#include <deque>
#include <vector>
#include <functional>

namespace {
using Byte=std::uint8_t;
using Bytes=std::vector<Byte>;
const std::array<Byte,7> version={{3,6,0,0,2,0,1}};

// 試験専用の相手。NXPが生成した送信フレームの順序とCRCを別に照合する。
Bytes frame(Byte node,Byte pcb,const Bytes& data){
	Bytes out{node,pcb,static_cast<Byte>(data.size())};
	out.insert(out.end(),data.begin(),data.end());
	unsigned crc=0xffff;
	for(auto b:out){
		crc^=b;
		for(unsigned i=0;i<8;++i){ crc=(crc>>1)^((crc&1)?0x8408:0); }
	}
	out.push_back(static_cast<Byte>(~crc));
	out.push_back(static_cast<Byte>(~crc>>8));
	return out;
}

struct Peer {
	enum Error { None, Crc, Node, Sequence, Length, Status, Mismatch, Retry, Wtx, Chain, Tlv, Timeout } error=None;
	unsigned target=0,frames=0,clocks=0,failAt=0,pulses=0,transactions=0,zeros=0;
	bool nack=false,ena=false,done=false,halted=true;
	std::uint32_t now=0xffff0000;
	std::deque<Byte> pending,fifo;
	Bytes tx;
	std::function<void()> enter;
	bool owner() const{ return true; }
	std::uint32_t us(){ return now+=10; }
	void isolate(){ halted=true; fifo.clear(); done=false; }
	void powerDown(){ if(enter){ enter(); } ena=false; ++pulses; }
	void releaseEnable(){ ena=true; }
	bool powered() const{ return ena; }
	bool linesHigh() const{ return true; }
	void releaseReset(){ halted=false; }
	bool resetDone() const{ return true; }
	bool configure(){ return true; }
	bool active() const{ return !halted; }
	bool configured() const{ return !halted; }
	bool fault() const{ return nack; }
	bool stopped() const{ return done; }
	bool idle() const{ return true; }
	bool available() const{ return !fifo.empty(); }
	bool writable() const{ return !halted; }
	Byte read(){ const auto b=fifo.front(); fifo.pop_front(); return b; }
	void acknowledgeStop(){ assert(done); done=false; }
	void respond(){
		assert(frames<3 && pending.empty());
		Byte seq=0;
		Bytes request,response;
		if(frames==0){ seq=0xc0; }
		else if(frames==1){ request={0,0xa4,4,0,16,0xa0,0,0,3,0x96,0x54,0x53,0,0,0,1,3,0,0,0,0,0}; }
		else{ seq=0x40; request={0x80,4,0,0x20,11}; response={0x41,7}; }
		assert(tx==frame(0x5a,seq,request));
		tx.clear();
		if(frames){
			response.insert(response.end(),version.begin(),version.end());
			response.push_back(0x90); response.push_back(0);
		}
		const auto fault=target==frames?error:None;
		Byte pcb=frames?seq:0xe0;
		switch(fault){
			case Status:response.back()=1; break;
			case Mismatch:response[frames==2?2:0]^=4; break;
			case Tlv:response[0]=0x42; break;
			case Sequence:pcb^=0x40; break;
			case Retry:pcb=0x82; break;
			case Wtx:pcb=0xc3; break;
			case Chain:pcb=0x20; break;
			case Length:response.push_back(0); break;
			case Timeout:now+=500000; break;
			default:break;
		}
		auto bytes=frame(fault==Node?0:0xa5,pcb,response);
		if(fault==Crc){ bytes.back()^=1; }
		pending.insert(pending.end(),zeros*2,0);
		pending.insert(pending.end(),bytes.begin(),bytes.end());
		++frames;
	}
	void command(bool input,Byte data,bool last){
		assert(!halted && !done && !nack);
		if(++clocks==failAt){ nack=true; return; }
		if(enter){ enter(); }
		if(input){
			assert(!pending.empty());
			fifo.push_back(pending.front()); pending.pop_front();
		}else{
			assert(pending.empty());
			tx.push_back(data);
			if(last){ respond(); }
		}
		if(last){ done=true; ++transactions; }
	}
};
bool run(Peer& p){
	keycore::Se050T1Probe<Peer> probe(p);
	auto ok=probe.check(version);
	assert(p.halted && p.pulses==1 && p.frames<=3);
	return ok;
}
}

int main(){
	Peer p;
	assert(run(p) && p.frames==3 && p.transactions==12 && p.clocks==77 && p.pending.empty());
	for(unsigned i=1;i<=p.clocks;++i){
		Peer f;
		f.failAt=i;
		assert(!run(f) && f.clocks==i);
	}
	for(unsigned step=0;step<3;++step){
		for(auto fault:{Peer::Crc,Peer::Node,Peer::Sequence,Peer::Length,Peer::Retry,Peer::Wtx,Peer::Chain,
			Peer::Timeout,Peer::Status,Peer::Mismatch,Peer::Tlv}){
			if((!step && (fault==Peer::Status || fault==Peer::Mismatch)) || (step!=2 && fault==Peer::Tlv)){ continue; }
			Peer f;
			f.error=fault; f.target=step;
			assert(!run(f) && f.frames==step+1);
		}
	}
	Peer before,after;
	before.zeros=32; after.zeros=33;
	assert(run(before) && !run(after));
	Peer q;
	keycore::Se050T1Probe<Peer> probe(q);
	auto wrong=version; wrong[0]=7;
	assert(!probe.check(wrong) && !q.pulses);
	Peer nested;
	keycore::Se050T1Probe<Peer> other(nested);
	unsigned callbacks=0;
	q.enter=[&](){ ++callbacks; assert(!other.check(version) && !probe.check(version)); };
	assert(probe.check(version) && !nested.pulses && callbacks==78);
	std::puts("SE050 NXP T=1 resync, SELECT, GetVersion, 77 byte interruptions and response checks PASS");
}
