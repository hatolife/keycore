#include "physical_presence_bridge.h"
#include <tusb.h>
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
#include "entropy/capture_control.h"
#endif
extern "C" std::uint32_t keycore_usb_generation(void);
namespace {
keycore::PhysicalPresence presence;
keycore::PresenceBoard board;
bool active=false;
#ifdef SS44_FIDO_LOCAL_PRESENCE
bool boardConfigured=false;
#endif
bool online(){ return tud_mounted() && !tud_suspended(); }
keycore::PresenceInput input(){
	if(board.read){ return board.read(); }
	return {0,false,true,false};
}
}
namespace keycore {
bool configurePresence(const PresenceBoard& next){
	if(active || !PhysicalPresence::valid(next.policy,next.localKeys)){ return false; }
	if(next.policy.mode==PresenceMode::Bootsel && !next.bootselAvailable){ return false; }
	if(next.policy.mode==PresenceMode::Dedicated && !next.dedicatedAvailable){ return false; }
	if(next.policy.mode!=PresenceMode::Bootsel && !next.read){ return false; }
	board=next;
#ifdef SS44_FIDO_LOCAL_PRESENCE
	boardConfigured=true;
#endif
	return true;
}
bool presenceActive(){ return active; }
PresenceEvent presenceStatus(){ return presence.event(); }
bool presenceGestureArmed(){ return active && presence.gestureArmed(); }
bool presenceGestureComplete(){ return active && presence.gestureComplete(); }
}
extern "C" bool keycore_presence_begin(std::uint32_t now,std::uint32_t timeout){
	if(active || !online()){ return false; }
#ifdef SS44_FIDO_LOCAL_PRESENCE
	if(!boardConfigured){ return false; }
#endif
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	if(keycore_entropy_capture_blocked()){ return false; }
#endif
	const auto generation=keycore_usb_generation();
	const auto sample=input();
	if(!sample.trusted || !online() || generation!=keycore_usb_generation()){ return false; }
	active=presence.begin(board.policy,board.localKeys,board.bootselAvailable,board.dedicatedAvailable,now,timeout,generation,sample.settingActive);
	return active;
}
extern "C" int keycore_presence_poll(bool bootsel,std::uint32_t now){
	if(!active){ return 2; }
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	if(keycore_entropy_capture_blocked()){ return 2; }
#endif
	const auto sample=input();
	presence.sample(sample.localPressed,bootsel,sample.dedicated,now,keycore_usb_generation(),sample.trusted && online(),sample.settingActive);
	if(presence.event()==keycore::PresenceEvent::Waiting){ return 0; }
	if(online() && presence.take(now,keycore_usb_generation(),sample.settingActive)){ return 1; }
	return 2;
}
extern "C" void keycore_presence_end(void){ presence.cancel(); active=false; }
