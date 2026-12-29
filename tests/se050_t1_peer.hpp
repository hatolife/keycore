#pragma once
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
	std::function<Bytes(const Bytes&)> session;
	std::function<void(bool,Byte)> observe;
	std::array<Byte,7> selected=version;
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
		assert((frames<3 || session) && pending.empty());
		Byte seq=0;
		Bytes request,response;
		if(frames==0){ seq=0xc0; }
		else if(frames==1){ request={0,0xa4,4,0,16,0xa0,0,0,3,0x96,0x54,0x53,0,0,0,1,3,0,0,0,0,0}; }
		else if(frames==2){ seq=0x40; request={0x80,4,0,0x20,11}; response={0x41,7}; }
		else{
			seq=(frames&1u)?0:0x40;
			assert(tx.size()>=5);
			request.assign(tx.begin()+3,tx.end()-2);
		}
		assert(tx==frame(0x5a,seq,request));
		tx.clear();
		if(frames>2){ response=session(request); }
		else if(frames){
			response.insert(response.end(),selected.begin(),selected.end());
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
			if(observe){ observe(true,pending.front()); }
			fifo.push_back(pending.front()); pending.pop_front();
		}else{
			assert(pending.empty());
			if(observe){ observe(false,data); }
			tx.push_back(data);
			if(last){ respond(); }
		}
		if(last){ done=true; ++transactions; }
	}
};
}
