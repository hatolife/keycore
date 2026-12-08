#include "../keycore/auth/physical_presence.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
using namespace keycore;
int main(){
	PhysicalPresence p;
	std::uint32_t t=0;
	auto begin=[&](PresencePolicy policy){ assert(p.begin(policy,7,true,true,t,1000,1,false)); };
	auto step=[&](std::uint64_t keys,bool boot=false,bool dedicated=false){ p.sample(keys,boot,dedicated,t,1,true,false); t+=20; };
	auto stable=[&](std::uint64_t keys,bool boot=false,bool dedicated=false){ step(keys,boot,dedicated); step(keys,boot,dedicated); };
	begin({PresenceMode::Any,0,0}); stable(1); stable(0); assert(!p.take(t,1,false)); stable(4); stable(0); assert(p.take(t,1,false) && !p.take(t,1,false));
	begin({PresenceMode::Key,2,0}); stable(0); stable(1); stable(0); assert(!p.take(t,1,false)); stable(2); stable(0); assert(p.take(t,1,false));
	begin({PresenceMode::Chord,3,0}); stable(0); stable(1); stable(0); assert(!p.take(t,1,false)); stable(3); stable(1); assert(!p.take(t,1,false)); stable(0); assert(p.take(t,1,false));
	begin({PresenceMode::Hold,1,60}); stable(0); stable(1); stable(0); assert(!p.take(t,1,false)); stable(1); stable(1); step(1); stable(0); assert(p.take(t,1,false));
	begin({PresenceMode::Bootsel,0,0}); stable(0); stable(7); stable(0); assert(!p.take(t,1,false)); stable(0,true); stable(0); assert(!p.take(t,2,false)); assert(p.event()==PresenceEvent::Cancelled);
	begin({PresenceMode::Dedicated,0,0}); stable(0); stable(0,false,true); stable(0); assert(p.take(t,1,false));
	begin({PresenceMode::Any,0,0}); p.sample(1,false,false,t,1,false,false); assert(p.event()==PresenceEvent::Cancelled);
	begin({PresenceMode::Any,0,0}); p.sample(0,false,false,t,1,true,true); assert(p.event()==PresenceEvent::Cancelled);
	begin({PresenceMode::Any,0,0}); assert(!p.begin({},7,true,true,t,1000,1,false)); p.cancel(); assert(!p.take(t,1,false));
	begin({PresenceMode::Any,0,0}); p.sample(0,false,false,t+101,1,true,false); assert(p.event()==PresenceEvent::Failed);
	begin({PresenceMode::Any,0,0}); p.sample(0,false,false,t+1000,1,true,false); assert(p.event()==PresenceEvent::TimedOut);
	assert(!p.begin({PresenceMode::Key,8,0},7,true,true,t,1000,1,false));
	assert(!p.begin({PresenceMode::Bootsel,0,0},7,false,true,t,1000,1,false));
	assert(!p.begin({static_cast<PresenceMode>(255),0,0},7,true,true,t,1000,1,false));
	assert(!p.begin({},7,true,true,t,1000,1,true));
	begin({PresenceMode::Any,0,0}); stable(0); stable(1); stable(0); assert(!p.take(t+101,1,false));
	// 成立後であっても未消費の承認は信頼境界の失効を無視しない。
	for(unsigned reason=0;reason<5;++reason){
		begin({PresenceMode::Any,0,0}); stable(0); stable(1); stable(0); assert(p.event()==PresenceEvent::Accepted);
		std::uint32_t at=t;
		if(reason==3){ at+=101; }
		if(reason==4){ at+=1000; }
		p.sample(0,false,false,at,reason==2?2u:1u,reason!=0,reason==1);
		assert(!p.take(at,1,false));
		if(reason<3){ assert(p.event()==PresenceEvent::Cancelled); }
		else if(reason==3){ assert(p.event()==PresenceEvent::Failed); }
		else{ assert(p.event()==PresenceEvent::TimedOut); }
		t=at+20;
	}
	begin({PresenceMode::Any,0,0}); stable(0); stable(1); stable(0); step(0); assert(p.take(t,1,false));
	p.sample(0,false,false,t,2,false,true); assert(p.event()==PresenceEvent::Accepted && !p.take(t,1,false));
	t=0xffffffd0u; begin({PresenceMode::Any,0,0}); stable(0); stable(1); stable(0); assert(p.take(t,1,false));
}
