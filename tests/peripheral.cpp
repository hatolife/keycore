#include "peripheral.hpp"
#include <cassert>
#include <cstring>
using namespace keycore;
struct Fake {
	std::uint8_t data[7]={0x15,0,0,6,1,1,0};
	std::uint8_t status=0;
	unsigned calls=0, failAt=0, stopAt=0;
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
	RtcClockGuard guard(clock,rtc);
	std::uint64_t counter=99;
	assert(!guard.readCounter(1,30,counter) && counter==99);
	assert(!clock.synchronize(1,946684815000ULL,0,false,true));
	assert(clock.synchronize(1,946684815000ULL,100,true,true));
	assert(guard.readCounter(1,30,counter) && counter==946684815/30);
	f.data[0]=0x10; assert(!guard.readCounter(2,30,counter));
	f.data[0]=0x15; assert(!guard.readCounter(3,30,counter));
	assert(clock.synchronize(3,946684815000ULL,100,true,true));
	f.status=0x80; assert(!guard.readCounter(4,30,counter));
	f.status=0; assert(!guard.readCounter(5,30,counter));
	assert(clock.synchronize(5,946684800000ULL,100,true,true));
	f.data[0]=0; assert(!guard.readCounter(5,30,counter));
	PeripheralResources resources;
	assert(resources.claim(3,1,20,100));
	assert(!resources.claim(1,2,20,100));
	assert(!resources.claim(12,1,20,100));
	assert(!resources.claim(12,2,81,100));
	assert(!resources.claim(0x40000000,2,20,100));
	assert(resources.pins==3 && resources.buses==1 && resources.milliamps==20);
	assert(resources.claim(12,2,80,100));
}
