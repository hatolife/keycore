#include "peripheral.hpp"
#include <cassert>
#include <cstring>
using namespace keycore;
struct Fake {
	std::uint8_t data[7]={0x15,0,0,6,1,1,0};
	std::uint8_t status=0;
	unsigned calls=0, failAt=0, stopAt=0;
	std::uint64_t now=0, end=0;
	unsigned samples=0;
	static std::uint64_t time(void* ctx){
		auto& f=*static_cast<Fake*>(ctx);
		if(f.samples++%2==0){ return f.now; }
		return f.end;
	}
	static bool read(void* ctx,std::uint8_t addr,std::uint8_t reg,std::uint8_t* out,std::size_t size,std::uint32_t timeout){
		auto& f=*static_cast<Fake*>(ctx);
		assert(addr==0x68 && timeout==2000);
		++f.calls;
		if(f.calls==f.failAt){ return false; }
		if(reg==0x0f && size==1){ *out=f.status; if(f.calls==f.stopAt){ *out|=0x80; } return true; }
		assert(reg==0 && size==7);
		std::memcpy(out,f.data,size); return true;
	}
};
int main(){
	Fake f;
	PeripheralPort port;
	port.context=&f; port.readI2c=Fake::read;
	Ds3231 rtc(port);
	std::uint64_t seconds=0;
	assert(rtc.readUtc(seconds) && seconds==946684815);
	for(unsigned i=1;i<=3;++i){ f.calls=0; f.failAt=i; assert(!rtc.readUtc(seconds) && seconds==946684815); }
	f.failAt=0; f.status=0x80;
	assert(!rtc.readUtc(seconds));
	f.status=0; f.calls=0; f.stopAt=3;
	assert(!rtc.readUtc(seconds));
	f.stopAt=0;
	f.data[2]=0x40; assert(!rtc.readUtc(seconds)); f.data[2]=0;
	f.data[0]=0x6a; assert(!rtc.readUtc(seconds)); f.data[0]=0x15;
	f.data[4]=0x29; f.data[5]=2; f.data[6]=1; assert(!rtc.readUtc(seconds));
	f.data[6]=0; assert(rtc.readUtc(seconds) && seconds==951782415);
	f.data[5]=0x82; assert(!rtc.readUtc(seconds));
	f.data[4]=1; f.data[5]=1;
	OathClock clock;
	RtcClockGuard guard(clock,rtc,&f,Fake::time);
	std::uint64_t counter=99;
	auto read=[&](std::uint64_t start,std::uint64_t finish){ f.now=start; f.end=finish; f.samples=0; return guard.readCounter(30,counter); };
	assert(!read(1,1) && counter==99);
	assert(!clock.synchronize(1,946684815000ULL,0,false,true));
	assert(clock.synchronize(1,946684815000ULL,100,true,true));
	assert(read(1,7) && counter==946684815/30);
	f.data[0]=0x10; assert(!read(8,8));
	f.data[0]=0x15; assert(!read(9,9));
	assert(clock.synchronize(9,946684815000ULL,100,true,true));
	f.status=0x80; assert(!read(10,10));
	f.status=0; assert(!read(11,11));
	assert(clock.synchronize(11,946684800000ULL,100,true,true));
	f.data[0]=0; assert(!read(11,11));
	f.data[0]=0x15;
	assert(clock.synchronize(12,946684815000ULL,0,true,true));
	assert(!read(12,23)); // 処理中断で全体期限を超過する。
	assert(!read(24,24));
	assert(clock.synchronize(24,946684815000ULL,0,true,true));
	assert(!read(25,24)); // 単調時計が逆行する。
	assert(!read(26,26));
	assert(clock.synchronize(26,946684829995ULL,0,true,true));
	f.data[0]=0x29;
	assert(!read(26,32)); // 通信中にTOTPの更新境界を跨ぐ。
	f.data[0]=0x30;
	assert(read(40,40)); // 境界を通過した後は再同期せず使用できる。
	assert(clock.synchronize(41,946684815000ULL,0,true,true));
	f.data[0]=0x15;
	assert(!read(41+OathClock::MaxAgeMs-1,41+OathClock::MaxAgeMs));
	RtcClockGuard noTimer(clock,rtc,nullptr,nullptr);
	assert(!noTimer.readCounter(30,counter));
	PeripheralResources resources;
	assert(resources.claim(3,1,20,100));
	assert(!resources.claim(1,2,20,100));
	assert(!resources.claim(12,1,20,100));
	assert(!resources.claim(12,2,81,100));
	assert(!resources.claim(0x40000000,2,20,100));
	assert(resources.pins==3 && resources.buses==1 && resources.milliamps==20);
	assert(resources.claim(12,2,80,100));
}
