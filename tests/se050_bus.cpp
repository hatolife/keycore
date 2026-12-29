#include "../keycore/platform/rp2350/se050_bus.hpp"
#include <cassert>
#include <algorithm>
#include <cstdio>
#include <deque>
#include <functional>
#include <vector>

namespace {
struct Port {
	std::uint32_t now=0xfffff800,delta=10;
	unsigned isolates=0,resets=0,pulses=0,opens=0,acks=0,commands=0,reads=0,last=0,start=0,enabledAt=0;
	unsigned failAfter=0,dropAt=0,stretch=0,stallAfter=0,regressAt=0,delayUntil=0;
	bool valid=true,ena=true,high=true,detected=false,busy=false,nack=false,halted=true,writeable=true;
	bool badLow=false,badHigh=false,stuckReset=false,disable=false,badClock=false,missingStop=false;
	bool shortRead=false,lateFault=false,earlyStop=false,stuckActive=false,drift=false,extra=false;
	std::deque<std::uint8_t> fifo;
	std::vector<std::uint8_t> bytes;
	std::function<void()> callback;
	bool owner() const{ return valid; }
	std::uint32_t us(){
		if(stallAfter && commands>=stallAfter){ return now; }
		if(regressAt && commands>=regressAt){ return --now; }
		return now+=delta;
	}
	void isolate(){ ++isolates; halted=true; busy=detected=nack=false; fifo.clear(); }
	void powerDown(){ ++pulses; start=now; ena=badLow; }
	void releaseEnable(){ assert(now-start>=2000); ++opens; ena=!badHigh; enabledAt=now; }
	bool powered() const{ return ena; }
	bool linesHigh() const{ return high; }
	void releaseReset(){ assert(now-enabledAt>=20000 && ena && high); ++resets; }
	bool resetDone() const{ return !stuckReset; }
	bool configure(){ halted=false; return !badClock; }
	bool active() const{ return !disable; }
	bool configured() const{ return ena && !halted && !drift; }
	bool fault() const{ return nack; }
	bool stopped() const{ return detected; }
	bool idle() const{ return !busy; }
	bool available() const{ return commands>=delayUntil && !fifo.empty(); }
	bool writable(){ if(stretch){ --stretch; return false; } return writeable; }
	void command(bool read,std::uint8_t b,bool end){
		assert(ena && !halted && !detected && writeable);
		++commands; busy=true;
		if(callback){ callback(); }
		if(dropAt==commands){ drift=true; }
		if(failAfter==commands){ nack=true; return; }
		if(read){
			assert(!b);
			if(!shortRead || !end){ fifo.push_back(static_cast<std::uint8_t>(commands)); }
			if(extra && end){ fifo.push_back(0xfe); }
		}else{ bytes.push_back(b); }
		if(end || earlyStop){ ++last; detected=!missingStop; busy=stuckActive; }
	}
	std::uint8_t read(){ assert(available()); auto b=fifo.front(); fifo.pop_front(); ++reads; return b; }
	void acknowledgeStop(){ assert(detected && !busy); ++acks; detected=false; nack=lateFault; }
};
using Bus=keycore::Se050Bus<Port>;

void normal(){
	Port p;
	Bus link(p);
	p.valid=false;
	assert(!link.powerCycle() && !p.isolates);
	p.valid=true;
	const auto session=link.powerCycle();
	assert(session && p.now<100000 && link.current(session));
	assert(!link.powerCycle() && p.pulses==1);
	Bus::Buffer data;
	for(std::size_t n=1;n<=data.size();++n){
		const auto first=p.commands;
		p.stretch=50;
		assert(link.receive(session,data,n));
		for(unsigned i=0;i<data.size();++i){
			assert(data.data()[i]==(i<n?static_cast<std::uint8_t>(first+i+1):0));
		}
		p.bytes.clear();
		assert(link.send(session,data.data(),n));
		assert(p.bytes.size()==n && std::equal(p.bytes.begin(),p.bytes.end(),data.data()));
		assert(p.acks==2*n && p.last==p.acks);
	}
	p.valid=false;
	assert(!link.send(session,data.data(),1) && !link.current(session));
	link.close(session);
	p.valid=true;
	assert(link.current(session));
	std::uint8_t value=1;
	p.callback=[&](){ assert(!link.send(session,&value,1)); link.close(session); };
	assert(link.send(session,&value,1) && link.current(session));
	p.callback={};
	link.close(session);
	assert(!link.current(session) && p.halted);
	auto next=link.powerCycle();
	assert(next && next!=session && !link.send(session,&value,1));
	link.close(session); assert(link.current(next));
	// FIFOに未回収の読出しが8件あると追加要求を出さない。
	p.delayUntil=p.commands+9;
	const auto start=p.commands;
	assert(!link.receive(next,data,12) && p.commands==start+8 && !link.current(next));
}
void initialization(){
	for(int mode=0;mode<9;++mode){
		Port p; Bus link(p);
		switch(mode){
			case 0:p.badHigh=true; break;
			case 1:p.badLow=true; break;
			case 2:p.high=false; break;
			case 3:p.stuckReset=true; break;
			case 4:p.disable=true; break;
			case 5:p.delta=0; break;
			case 6:p.delta=100000; break;
			case 7:p.badClock=true; break;
			case 8:p.drift=true; break;
		}
		assert(!link.powerCycle() && p.halted && !p.commands && p.pulses==1);
		if(mode==2 || mode==1){ assert(!p.opens); }
	}
}
void failures(){
	for(int mode=0;mode<19;++mode){
		Port p; Bus link(p); const auto token=link.powerCycle();
		Bus::Buffer data;
		std::fill_n(data.data(),data.size(),0x5a);
		std::size_t count=10;
		switch(mode){
			case 0:count=0; break;
			case 1:count=data.size()+1; break;
			case 2:p.high=false; break;
			case 3:p.busy=true; break;
			case 4:p.detected=true; break;
			case 5:p.fifo.push_back(5); break;
			case 6:p.writeable=false; break;
			case 7:p.missingStop=true; break;
			case 8:p.stuckActive=true; break;
			case 9:p.shortRead=true; break;
			case 10:p.earlyStop=true; break;
			case 11:p.lateFault=true; break;
			case 12:p.extra=true; break;
			case 13:p.regressAt=4; break;
			case 14:p.stallAfter=5; break;
			case 15:p.dropAt=6; break;
			case 16:p.delta=100000; break;
			case 17:p.nack=true; break;
			case 18:p.ena=false; break;
		}
		assert(!link.receive(token,data,count));
		assert(p.halted && !link.current(token));
		for(unsigned i=0;i<data.size();++i){ assert(!data.data()[i]); }
		const auto before=p.commands;
		assert(!link.send(token,data.data(),1) && p.commands==before && p.pulses==1);
	}
	for(unsigned n=1;n<=Bus::MaxBytes;++n){
		for(bool read:{false,true}){
			Port p; Bus link(p); const auto token=link.powerCycle();
			Bus::Buffer data;
			p.failAfter=n;
			assert(!(read?link.receive(token,data,data.size()):link.send(token,data.data(),data.size())));
			assert(p.commands==n && p.halted && !link.current(token) && !p.acks);
			for(unsigned i=0;i<data.size();++i){ assert(!data.data()[i]); }
		}
	}
	Port p; Bus link(p); auto token=link.powerCycle();
	assert(!link.send(token,nullptr,4) && !p.commands && p.halted);
}
}
int main(){
	normal(); initialization(); failures();
	std::puts("SE050 I2C bus limits, 260 lengths and 520 interrupted transfers PASS");
}
