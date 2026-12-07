#include <dance_pipeline.hpp>
#include <mod_tap.hpp>
#include <layer_tap.hpp>
#include <keyboard_hid.hpp>
#include <array>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Output { std::size_t slot; Action a; bool down; };
void testSlots(){
	std::array<TapState,5> normal{}; std::array<DanceState,5> dancing{};
	const Action actions[]={key(4),key(4),modTap(4,2),key(4),layerTap(5,1)};
	const DanceBinding binding{{key(4),key(6),{}},key(4,4),2};
	auto resolve=[&](std::size_t i){ return actions[i]; };
	auto resolveDance=[&](std::size_t i){ if(i==3){ return binding; } return DanceBinding{}; };
	Hid hid; std::vector<Output> out; std::array<bool,5> active{};
	auto emit=[&](std::size_t slot,Action a,bool down){ CHECK(slot<active.size() && active[slot]!=down); active[slot]=down; out.push_back({slot,a,down}); hid.apply(a,down); };
	DancePipeline<decltype(resolve),decltype(resolveDance),decltype(emit)> engine(normal.data(),dancing.data(),normal.size(),100,80,resolve,resolveDance,emit);
	engine.event({0,true,0}); engine.event({1,true,1}); CHECK(out.size()==2 && out[0].slot==0 && out[1].slot==1 && hid.pressed(4));
	engine.event({0,false,2}); CHECK(out.back().slot==0 && !out.back().down && hid.pressed(4)); engine.event({1,false,3,true}); CHECK(out.back().slot==1 && !out.back().down && !hid.pressed(4));
	engine.event({2,true,10}); engine.event({2,false,11}); CHECK(out[out.size()-2].slot==2 && out[out.size()-2].a.usage==4 && out.back().slot==2 && !out.back().down);
	engine.event({2,true,20}); engine.tick(120); CHECK(out.back().slot==2 && out.back().a.usage==0 && out.back().a.mods==2); engine.event({2,false,121,true}); CHECK(out.back().slot==2 && !out.back().down && hid.report()==Report{});
	engine.event({3,true,130}); engine.event({3,false,131}); engine.tick(211); CHECK(out[out.size()-2].slot==3 && out[out.size()-2].a.usage==4 && out.back().slot==3 && !out.back().down);
	engine.event({3,true,220}); engine.event({3,false,221}); engine.event({3,true,230}); engine.tick(310); CHECK(out[out.size()-3].slot==3 && out[out.size()-3].a.usage==4 && out[out.size()-3].down && !out[out.size()-2].down && out.back().slot==3 && out.back().a.mods==4 && out.back().down);
	engine.event({3,false,311,true}); CHECK(out.back().slot==3 && !out.back().down && hid.report()==Report{});
	engine.event({4,true,320}); engine.event({0,true,321}); CHECK(out[out.size()-2].slot==4 && out[out.size()-2].a.layer==1 && out.back().slot==0); engine.cancelAll(322); CHECK(hid.report()==Report{} && engine.idle());
	for(bool b:active){ CHECK(!b); }
}
int main(){ testSlots(); std::cout<<"Logical output slots PASS\n"; }
