#include "physical_presence_bridge.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
static std::uint32_t generation=1;
static bool mounted=true,suspended=false;
static keycore::PresenceInput sample{0,false,true,false};
extern "C" std::uint32_t keycore_usb_generation(void){ return generation; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return suspended; }
static keycore::PresenceInput read(){ return sample; }
// 同じ試験をPicoとSS44の明示構成で実行する。
int main(){
	using namespace keycore;
	assert(!keycore_presence_begin(0,5000));
	assert(!configurePresence({{PresenceMode::Hold,8,1000},7,false,false,read}));
	assert(!keycore_presence_begin(0,5000));
	assert(configurePresence({{PresenceMode::Hold,4,1000},7,false,false,read}));
	sample.localPressed=4;
	assert(keycore_presence_begin(0,5000));
	for(std::uint32_t t=0;t<=1200;t+=20){ assert(keycore_presence_poll(true,t)==0); }
	sample.localPressed=0;
	assert(keycore_presence_poll(true,1220)==0);
	assert(keycore_presence_poll(true,1240)==0);
	sample.localPressed=1;
	assert(keycore_presence_poll(true,1260)==0);
	assert(keycore_presence_poll(true,1280)==0);
	sample.localPressed=4;
	for(std::uint32_t t=1300;t<=2320;t+=20){ assert(keycore_presence_poll(false,t)==0); }
	sample.localPressed=0;
	assert(keycore_presence_poll(false,2340)==0);
	assert(keycore_presence_poll(false,2360)==1);
	assert(keycore_presence_poll(false,2360)==2);
	keycore_presence_end_at(0,2360);
	assert(presenceNotice(2361)==PresenceEvent::Accepted);
	sample.settingActive=true;
	assert(!keycore_presence_begin(2400,5000));
	sample.settingActive=false;
	assert(keycore_presence_begin(2420,5000));
	sample.settingActive=true;
	assert(keycore_presence_poll(false,2440)==2);
	sample.settingActive=false;
	assert(keycore_presence_poll(false,2460)==2);
	keycore_presence_end();
	assert(keycore_presence_begin(2480,5000));
	++generation;
	assert(keycore_presence_poll(false,2500)==2);
	keycore_presence_end();
	assert(keycore_presence_begin(2520,5000));
	suspended=true;
	assert(keycore_presence_poll(false,2540)==2);
	keycore_presence_end();
}
