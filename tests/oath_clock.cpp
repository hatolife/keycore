#include "../keycore/auth/oath/clock.hpp"
#include <cassert>
#include <limits>
using keycore::OathClock;
int main(){
	OathClock clock;
	std::uint64_t seconds=99;
	std::uint32_t error=99;
	assert(!clock.read(0,seconds,error) && seconds==99 && error==99);
	assert(!clock.synchronize(1,1700000000000,100,false,true));
	assert(!clock.synchronize(1,1700000000000,100,true,false));
	assert(!clock.synchronize(1,1700000000000,5001,true,true));
	assert(!clock.synchronize(1,std::numeric_limits<std::uint64_t>::max(),100,true,true));
	assert(clock.synchronize(10,1700000000999,100,true,true));
	assert(clock.read(11,seconds,error) && seconds==1700000001 && error==101);
	assert(!clock.synchronize(12,0,0,true,false));
	assert(clock.read(1010,seconds,error) && seconds==1700000001 && error==101);
	assert(!clock.read(1009,seconds,error));
	assert(!clock.read(1010,seconds,error));
	assert(clock.synchronize(1010,1700000000000,4999,true,true));
	assert(clock.read(11010,seconds,error) && error==5000);
	assert(!clock.read(11011,seconds,error));
	assert(!clock.read(11012,seconds,error));
	assert(clock.synchronize(11012,1700000000000,0,true,true));
	assert(clock.read(11012+49999999,seconds,error) && error==5000);
	assert(!clock.read(11012+50000001,seconds,error));
	assert(clock.synchronize(60000000,1700000000000,0,true,true));
	assert(!clock.read(60000000+OathClock::MaxAgeMs,seconds,error));
	assert(clock.synchronize(150000000,1700000000000,0,true,true));
	clock.invalidate();
	assert(!clock.read(150000001,seconds,error));
	OathClock rebooted;
	assert(!rebooted.read(0,seconds,error));
	OathClock wrapped;
	assert(wrapped.synchronize(0xffffffffULL-5,1700000000000,0,true,true));
	assert(wrapped.read(0x100000000ULL+995,seconds,error) && seconds==1700000001);
	assert(!wrapped.read(0,seconds,error));
}
