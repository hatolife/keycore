#include "physical_presence_bridge.h"
#include "physical_presence.hpp"
#include <tusb.h>
extern "C" std::uint32_t keycore_usb_generation(void);
namespace {
keycore::PhysicalPresence presence;
bool online(){ return tud_mounted() && !tud_suspended(); }
}
extern "C" bool keycore_presence_begin(std::uint32_t now,std::uint32_t timeout){
	if(!online()){ return false; }
	return presence.begin({},0,true,false,now,timeout,keycore_usb_generation(),false);
}
extern "C" int keycore_presence_poll(bool bootsel,std::uint32_t now){
	presence.sample(0,bootsel,false,now,keycore_usb_generation(),online(),false);
	if(presence.event()==keycore::PresenceEvent::Waiting){ return 0; }
	if(online() && presence.take(now,keycore_usb_generation(),false)){ return 1; }
	return 2;
}
extern "C" void keycore_presence_end(void){ presence.cancel(); }
