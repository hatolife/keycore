#include <macro.hpp>
#include <keyboard_hid.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testPlayer(){
	MacroPlayer player; Hid hid; unsigned events=0; auto emit=[&](Action a,bool down){ CHECK(!a.layer && !a.dual && !a.transparent); ++events; hid.apply(a,down); };
	MacroStep script[]={{MacroOp::Press,4,2},{MacroOp::Wait,0,0,10},{MacroOp::Press,5},{MacroOp::Release,5},{MacroOp::Release,4,2}};
	CHECK(!player.start(nullptr,5,0) && !player.start(script,1,0));
	CHECK(player.start(script,5,0) && !player.start(script,5,0)); script[0].usage=6;
	hid.apply(key(4,2),true); player.tick(0,false,emit); CHECK(!events); player.tick(0,true,emit); CHECK(events==1 && hid.pressed(4) && !hid.pressed(6));
	player.tick(1,true,emit); player.tick(10,true,emit); CHECK(events==1); player.tick(11,false,emit); CHECK(events==1); player.tick(12,true,emit); CHECK(events==2 && hid.pressed(5));
	player.cancel(emit); CHECK(!player.active() && events==4 && hid.pressed(4) && !hid.pressed(5) && hid.report().mods==2);
	hid.apply(key(4,2),false); CHECK(hid.report()==Report{});
	script[0].usage=4; CHECK(player.start(script,5,UINT32_MAX-5)); player.tick(UINT32_MAX-5,true,emit); player.tick(UINT32_MAX-4,true,emit); player.tick(4,true,emit); CHECK(!hid.pressed(5)); player.tick(5,true,emit); CHECK(hid.pressed(5)); player.tick(6,true,emit); player.tick(7,true,emit); CHECK(!player.active() && hid.report()==Report{});
	CHECK(player.start(script,5,100)); player.tick(100,true,emit); player.tick(30100,false,emit); CHECK(!player.active() && hid.report()==Report{});
	const MacroStep tail[]={{MacroOp::Wait,0,0,5}}; CHECK(player.start(tail,1,0)); player.tick(0,true,emit); player.tick(4,true,emit); CHECK(player.active()); player.tick(5,true,emit); CHECK(!player.active());
}
void testInvalid(){
	MacroPlayer player; MacroStep steps[65]{};
	CHECK(!player.start(steps,65,0));
	const MacroStep bad[][2]={{{MacroOp::Release,4},{MacroOp::Press,4}},{{MacroOp::Press,4},{MacroOp::Press,4}},{{MacroOp::Press,0xe0},{MacroOp::Release,0xe0}},{{MacroOp::Press,1},{MacroOp::Release,1}},{{MacroOp::Wait,1,0,5},{MacroOp::Wait,0,0,5}},{{MacroOp::Wait,0,0,5001},{MacroOp::Wait,0,0,1}},{{MacroOp::Press,4,0,1},{MacroOp::Release,4}},{{static_cast<MacroOp>(255),4},{MacroOp::Release,4}}};
	for(const auto& s:bad){ CHECK(!player.start(s,2,0)); }
	for(unsigned i=0;i<5;++i){ steps[i]={MacroOp::Wait,0,0,5000}; } CHECK(!player.start(steps,5,0));
	for(unsigned i=0;i<9;++i){ steps[i]={MacroOp::Press,static_cast<std::uint8_t>(4+i)}; steps[9+i]={MacroOp::Release,static_cast<std::uint8_t>(4+i)}; } CHECK(!player.start(steps,18,0));
	const MacroStep mods[]={{MacroOp::Press,0,3},{MacroOp::Release,0,3}}; CHECK(player.start(mods,2,0)); Hid hid; auto emit=[&](Action a,bool down){ hid.apply(a,down); }; player.tick(0,true,emit); CHECK(hid.report().mods==3); player.tick(1,true,emit); CHECK(!player.active() && hid.report()==Report{});
}
void testSlots(){
	MacroPlayer player;
	const MacroStep steps[]={{MacroOp::Press,4},{MacroOp::Press,5},{MacroOp::Release,4},{MacroOp::Press,6},{MacroOp::Release,5},{MacroOp::Release,6}};
	std::array<unsigned,8> held{}; unsigned n=0;
	auto emit=[&](std::size_t slot,Action a,bool down){ CHECK(slot<held.size()); if(down){ CHECK(!held[slot]); held[slot]=a.usage; }else{ CHECK(held[slot]==a.usage); held[slot]=0; } ++n; };
	CHECK(player.start(steps,6,0)); for(unsigned i=0;i<4;++i){ player.tick(i,true,emit); } CHECK(held[0]==6 && held[1]==5 && n==4);
	player.cancel(emit); CHECK(n==6 && !held[0] && !held[1] && !player.active());
	CHECK(player.start(steps,6,10)); for(unsigned i=0;i<6;++i){ player.tick(10+i,true,emit); } CHECK(n==12 && !player.active()); for(auto x:held){ CHECK(!x); }
}
int main(){ testPlayer(); testInvalid(); testSlots(); std::cout<<"Macro PASS\n"; }
