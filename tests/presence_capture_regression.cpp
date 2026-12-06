#include "../keycore/auth/physical_presence_bridge.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
static bool blocked=false;
extern "C" bool keycore_entropy_capture_blocked(void){ return blocked; }
extern "C" std::uint32_t keycore_usb_generation(void){ return 1; }
bool tud_mounted(){ return true; }
bool tud_suspended(){ return false; }
int main(){
	blocked=true;
	assert(!keycore_presence_begin(0,1000));
	blocked=false;
	assert(keycore_presence_begin(0,1000));
	assert(keycore_presence_poll(false,0)==0 && keycore_presence_poll(false,20)==0);
	assert(keycore_presence_poll(true,40)==0 && keycore_presence_poll(true,60)==0);
	blocked=true;
	assert(keycore_presence_poll(false,80)==2);
	blocked=false;
	assert(keycore_presence_poll(false,100)==2 && keycore_presence_poll(false,120)==2);
	assert(keycore::presenceStatus()==keycore::PresenceEvent::Cancelled);
	keycore_presence_end();
	assert(keycore_presence_begin(140,1000));
	assert(keycore_presence_poll(false,140)==0 && keycore_presence_poll(false,160)==0);
	assert(keycore_presence_poll(true,180)==0 && keycore_presence_poll(true,200)==0);
	assert(keycore_presence_poll(false,220)==0 && keycore_presence_poll(false,240)==1);
	assert(keycore_presence_poll(false,240)==2);
	keycore_presence_end();
}
