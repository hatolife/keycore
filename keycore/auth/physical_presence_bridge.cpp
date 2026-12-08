#include "physical_presence_bridge.h"
#include <tusb.h>
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
#include "entropy/capture_control.h"
#endif
extern "C" std::uint32_t keycore_usb_generation(void);
namespace {
keycore::PhysicalPresence presence;
keycore::PresenceBoard board;
bool active=false,blocked=false;
keycore::PresenceEvent notice=keycore::PresenceEvent::Idle;
std::uint32_t noticeGeneration=0,noticeAt=0;
#if defined(SS44_FIDO_LOCAL_PRESENCE) || defined(KEYCORE_PICO_FIDO_LOCAL_PRESENCE)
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
	board=next; blocked=false;
#if defined(SS44_FIDO_LOCAL_PRESENCE) || defined(KEYCORE_PICO_FIDO_LOCAL_PRESENCE)
	boardConfigured=true;
#endif
	return true;
}
void blockPresenceConfiguration(){ blocked=true; presence.cancel(); notice=PresenceEvent::Idle; }
bool presenceActive(){ return active; }
PresenceEvent presenceStatus(){ return presence.event(); }
bool presenceGestureArmed(){ return active && presence.gestureArmed(); }
bool presenceGestureComplete(){ return active && presence.gestureComplete(); }
PresenceEvent presenceNotice(std::uint32_t now){
	if(blocked || !online() || !noticeGeneration || noticeGeneration!=keycore_usb_generation()){ return PresenceEvent::Idle; }
	if(active){ return PresenceEvent::Waiting; }
	if(now-noticeAt>=1500u){ return PresenceEvent::Idle; }
	return notice;
}
}
extern "C" bool keycore_presence_begin(std::uint32_t now,std::uint32_t timeout){
	if(active || blocked){ return false; }
	notice=keycore::PresenceEvent::Idle; noticeGeneration=keycore_usb_generation(); noticeAt=now;
	if(!online()){ return false; }
#if defined(SS44_FIDO_LOCAL_PRESENCE) || defined(KEYCORE_PICO_FIDO_LOCAL_PRESENCE)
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
	if(!active || blocked){ return 2; }
#ifdef KEYCORE_ENTROPY_EXPERIMENTAL_ROSC
	// 競合で拒否した要求は収集終了後にも再開させない。
	if(keycore_entropy_capture_blocked()){ presence.cancel(); return 2; }
#endif
	const auto sample=input();
	presence.sample(sample.localPressed,bootsel,sample.dedicated,now,keycore_usb_generation(),sample.trusted && online(),sample.settingActive);
	if(presence.event()==keycore::PresenceEvent::Waiting){ return 0; }
	if(online() && presence.take(now,keycore_usb_generation(),sample.settingActive)){ return 1; }
	return 2;
}
extern "C" void keycore_presence_end(void){ presence.cancel(); active=false; notice=keycore::PresenceEvent::Idle; }
extern "C" void keycore_presence_end_at(int result,std::uint32_t now){
	using E=keycore::PresenceEvent;
	auto event=E::Failed;
	if(result==0 && active && presence.event()==E::Accepted){ event=E::Accepted; }
	else if(result==1){ event=E::TimedOut; }
	else if(result==2 && active && (presence.event()==E::Waiting || presence.event()==E::Cancelled)){ event=E::Cancelled; }
	presence.cancel(); active=false; notice=event; noticeAt=now;
}
