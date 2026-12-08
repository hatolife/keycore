#include <keycore/mono_led_notice.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Port {
	bool collision=false, free=true, owner=false, configOk=true, writeOk=true, level=false;
	unsigned configurations=0,writes=0;
	bool conflict(unsigned pin){ CHECK(pin==25); return collision; }
	bool unclaimed(unsigned pin){ CHECK(pin==25); return free; }
	bool configure(unsigned pin,bool off){ CHECK(pin==25); ++configurations; level=off; owner=configOk; return configOk; }
	bool owned(unsigned pin){ CHECK(pin==25); return owner; }
	bool write(unsigned pin,bool high){ CHECK(pin==25); ++writes; if(!writeOk){ return false; } level=high; return true; }
};
MonoLedBoard board(bool activeHigh=true){ return {25,activeHigh,MonoLedDrive::PushPull,1u<<25,1u<<8}; }
void patterns(){
	for(bool high:{false,true}){
		Port p; MonoLedNotice<Port> led(p,board(high)); ConfigNoticePolicy policy; policy.style=ConfigNoticeStyle::Mono;
		const ConfigNotice states[]={ConfigNotice::SessionWaiting,ConfigNotice::SessionActive,ConfigNotice::SaveWaiting,ConfigNotice::Saving,ConfigNotice::Uncertain};
		for(auto state:states){
			for(std::uint32_t t=0;t<4000;t+=25){
				ConfigNoticeFrame expected; CHECK(configNoticeFrame(state,policy,t,false,expected));
				CHECK(led.update(state,policy,t,false)); CHECK(p.level==((expected.brightness!=0)==high));
			}
		}
		CHECK(p.configurations==1);
		ConfigNoticeFrame upper{2,3};
		CHECK(led.update(ConfigNotice::SessionActive,policy,0,true,&upper) && p.level==high);
		CHECK(led.update(ConfigNotice::SessionActive,policy,0,true) && p.level!=high);
		upper={}; CHECK(led.update(ConfigNotice::SessionActive,policy,0,true,&upper) && p.level!=high);
		policy.style=ConfigNoticeStyle::None; CHECK(led.update(ConfigNotice::SessionActive,policy,0,false) && p.level!=high);
		policy.style=ConfigNoticeStyle::Rgb; CHECK(led.update(ConfigNotice::SessionActive,policy,0,false) && p.level==high);
	}
}
void failures(){
	ConfigNoticePolicy policy; policy.style=ConfigNoticeStyle::Mono;
	auto update=[&](MonoLedNotice<Port>& led){ return led.update(ConfigNotice::SessionActive,policy,0,false); };
	{ Port p; MonoLedNotice<Port> led(p,{}); CHECK(!update(led) && !p.configurations && !p.writes); }
	{ Port p; auto b=board(); b.pin=32; MonoLedNotice<Port> led(p,b); CHECK(!update(led) && !p.configurations); }
	{ Port p; auto b=board(); b.reservedPins|=1u<<25; MonoLedNotice<Port> led(p,b); CHECK(!update(led) && !p.configurations); }
	{ Port p; auto b=board(); b.ownedPins=0; MonoLedNotice<Port> led(p,b); CHECK(!update(led) && !p.configurations); }
	{ Port p; p.collision=true; MonoLedNotice<Port> led(p,board()); CHECK(!update(led)); p.collision=false; CHECK(!update(led) && !p.configurations); }
	{ Port p; p.free=false; MonoLedNotice<Port> led(p,board()); CHECK(!update(led) && !p.configurations); }
	{ Port p; p.configOk=false; MonoLedNotice<Port> led(p,board()); CHECK(!update(led)); p.configOk=true; CHECK(!update(led) && p.configurations==1 && !p.writes); }
	{ Port p; MonoLedNotice<Port> led(p,board()); CHECK(update(led)); p.owner=false; CHECK(!update(led)); p.owner=true; CHECK(!update(led) && p.writes==1); }
	{ Port p; MonoLedNotice<Port> led(p,board()); CHECK(update(led)); p.collision=true; CHECK(!update(led) && p.writes==1); }
	{ Port p; p.writeOk=false; MonoLedNotice<Port> led(p,board()); CHECK(!update(led)); p.writeOk=true; CHECK(!update(led) && p.writes==1); }
	{ Port p; MonoLedNotice<Port> led(p,board()); ConfigNoticePolicy disabled; CHECK(!led.update(ConfigNotice::SessionActive,disabled,0,false) && !p.configurations); CHECK(update(led)); }
}
int main(){ patterns(); failures(); std::cout<<"mono LED notice PASS\n"; }
