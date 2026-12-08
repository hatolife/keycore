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
static keycore::PresenceInput sample{0,false,true,false};
static keycore::PresenceInput read(){ return sample; }
void testBoard(){
	using namespace keycore;
	mounted=true;
	PresenceBoard board{{PresenceMode::Key,2,0},7,false,false,read};
	assert(configurePresence(board));
	assert(!configurePresence({{PresenceMode::Key,8,0},7,false,false,read}));
	assert(!configurePresence({{PresenceMode::Dedicated,0,0},7,false,false,read}));
	assert(!configurePresence({{PresenceMode::Any,0,0},7,false,false,nullptr}));
	sample.settingActive=true; assert(!keycore_presence_begin(300,1000));
	sample.settingActive=false; sample.trusted=false; assert(!keycore_presence_begin(300,1000));
	sample.trusted=true; assert(keycore_presence_begin(300,1000));
	assert(presenceActive() && presenceStatus()==PresenceEvent::Waiting);
	assert(!configurePresence({}));
	assert(keycore_presence_poll(false,300)==0); assert(keycore_presence_poll(false,320)==0);
	assert(keycore_presence_poll(true,340)==0); assert(keycore_presence_poll(true,360)==0);
	sample.localPressed=1; assert(keycore_presence_poll(false,380)==0); assert(keycore_presence_poll(false,400)==0);
	sample.localPressed=2; assert(keycore_presence_poll(false,420)==0); assert(keycore_presence_poll(false,440)==0);
	sample.localPressed=0; assert(keycore_presence_poll(false,460)==0); assert(keycore_presence_poll(false,480)==1);
	assert(presenceStatus()==PresenceEvent::Accepted && !keycore_presence_begin(480,1000));
	assert(keycore_presence_poll(false,480)==2); keycore_presence_end(); assert(!presenceActive());
	assert(keycore_presence_begin(500,1000)); sample.settingActive=true;
	assert(keycore_presence_poll(false,500)==2 && presenceStatus()==PresenceEvent::Cancelled); keycore_presence_end();
	sample.settingActive=false; assert(keycore_presence_begin(520,1000)); sample.trusted=false;
	assert(keycore_presence_poll(false,520)==2 && presenceStatus()==PresenceEvent::Cancelled); keycore_presence_end();
	sample.trusted=true; assert(keycore_presence_begin(540,1000)); ++generation;
	assert(keycore_presence_poll(false,540)==2); keycore_presence_end();
	assert(configurePresence({{PresenceMode::Dedicated,0,0},0,false,true,read}));
	assert(keycore_presence_begin(560,1000)); assert(keycore_presence_poll(false,560)==0); assert(keycore_presence_poll(false,580)==0);
	sample.dedicated=true; assert(keycore_presence_poll(false,600)==0); assert(keycore_presence_poll(false,620)==0);
	sample.dedicated=false; assert(keycore_presence_poll(false,640)==0); assert(keycore_presence_poll(false,660)==1); keycore_presence_end();
	assert(configurePresence({}));
}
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
	testBoard();
	// 保護設定の故障後は標準BOOTSELも再設定まで暗黙利用しない。
	keycore::blockPresenceConfiguration();
	assert(!keycore_presence_begin(680,1000) && keycore::presenceNotice(680)==keycore::PresenceEvent::Idle);
	assert(!keycore::configurePresence({{keycore::PresenceMode::Key,8,0},7,false,false,read}));
	assert(!keycore_presence_begin(680,1000));
	assert(keycore::configurePresence({}) && keycore_presence_begin(680,1000));
	keycore::blockPresenceConfiguration(); assert(keycore_presence_poll(true,700)==2);
	keycore_presence_end(); assert(!keycore_presence_begin(720,1000));
	assert(keycore::configurePresence({}) && keycore_presence_begin(720,1000)); keycore_presence_end();
}
