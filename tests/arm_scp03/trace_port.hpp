#pragma once

namespace {
// ホストの一時鍵で生成した1回分の応答だけを返す。全出力バイトと転送方向を照合する。
struct Port {
	Word now=0xffff0000,offset=0,pulses=0,limit=0;
	const Byte* trace=nullptr;
	bool halted=true,poweredUp=false,ready=false,done=false,lose=false;
	Byte value=0;
	bool owner() const{ return true; }
	Word us(){ return now+=10; }
	void isolate(){ halted=true; done=false; ready=false; }
	void powerDown(){ poweredUp=false; ++pulses; }
	void releaseEnable(){ poweredUp=true; }
	bool powered() const{ return poweredUp; }
	bool linesHigh() const{ return true; }
	void releaseReset(){ halted=false; }
	bool resetDone() const{ return true; }
	bool configure(){ return true; }
	bool active() const{ return !halted; }
	bool configured() const{ return !halted; }
	bool fault() const{ return false; }
	bool stopped() const{ return done; }
	bool idle() const{ return true; }
	bool available() const{ return ready; }
	bool writable() const{ return !halted; }
	Byte read(){ CHECK(ready); ready=false; return value; }
	void acknowledgeStop(){ CHECK(done); done=false; }
	void command(bool input,Byte data,bool last){
		CHECK(!halted && !ready && !done && offset<limit);
		const auto* next=trace+offset*2;
		CHECK(next[0]==(input?1:0));
		if(input){
			value=next[1];
			if(lose && offset==limit-1){ value^=1; }
			ready=true;
		}else{ CHECK(data==next[1]); }
		++offset; done=last;
	}
};
}
