#include "../keycore/auth/physical_presence_bridge.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdint>
static std::uint32_t generation=1;
static bool mounted=true,suspended=false;
extern "C" std::uint32_t keycore_usb_generation(void){ return generation; }
bool tud_mounted(){ return mounted; }
bool tud_suspended(){ return suspended; }
int main(){
	assert(keycore_presence_begin(0,1000));
	assert(!keycore_presence_begin(0,1000));
	assert(keycore_presence_poll(false,0)==0);
	assert(keycore_presence_poll(false,20)==0);
	assert(keycore_presence_poll(true,40)==0);
	assert(keycore_presence_poll(true,60)==0);
	assert(keycore_presence_poll(false,80)==0);
	assert(keycore_presence_poll(false,100)==1);
	assert(keycore_presence_poll(false,100)==2);
	keycore_presence_end();
	assert(keycore_presence_begin(120,1000)); ++generation;
	assert(keycore_presence_poll(false,120)==2); keycore_presence_end();
	assert(keycore_presence_begin(140,1000)); suspended=true;
	assert(keycore_presence_poll(false,140)==2); keycore_presence_end();
	assert(!keycore_presence_begin(160,1000)); suspended=false;
	assert(keycore_presence_begin(180,1000)); keycore_presence_end();
	assert(keycore_presence_poll(false,180)==2);
	assert(keycore_presence_begin(200,1000)); mounted=false;
	assert(keycore_presence_poll(false,200)==2); keycore_presence_end();
	assert(!keycore_presence_begin(220,1000));
}
