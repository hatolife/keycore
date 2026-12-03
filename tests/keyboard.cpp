#include <debounce.hpp>
#include <keyboard_hid.hpp>
#include <mod_tap.hpp>
#include <layer_tap.hpp>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <type_traits>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
int main(){
	Debounce d; CHECK(!d.update(true,0,5)); CHECK(!d.update(false,2,5)); CHECK(!d.update(true,3,5)); CHECK(d.update(true,8,5)); CHECK(d.stable);
	Action map[]={modTap(4,2),layerTap(5,1),key(6),transparent(),transparent(),key(7)};
	LayerMap layers(map,3,2); Hid hid; ReportQueue q; TapState states[3]{};
	auto resolve=[&](std::size_t i){ return layers.resolve(i); };
	auto emit=[&](Action a,bool down){ layers.hold(a.layer,down); hid.apply(a,down); q.push(hid.report()); };
	TapHold<decltype(resolve),decltype(emit)> engine(states,3,175,resolve,emit);
	engine.event({0,true,10}); engine.event({0,false,20}); CHECK(q.front() && q.front()->keys[0]==4); q.pop(); CHECK(q.front() && q.front()->keys[0]==0); q.pop();
	engine.event({0,true,30}); engine.event({2,true,40}); CHECK(hid.report().mods==2 && hid.report().keys[0]==6); engine.event({0,false,50}); CHECK(hid.report().mods==0 && hid.report().keys[0]==6); engine.event({2,false,60});
	engine.event({1,true,70}); engine.event({2,true,80}); CHECK(hid.report().keys[0]==7); engine.event({1,false,90}); CHECK(hid.report().keys[0]==7); engine.event({2,false,100}); CHECK(hid.report()==Report{});
	engine.event({0,true,110}); engine.event({0,false,400,true}); CHECK(hid.report()==Report{});
	engine.event({0,true,0xffffffF0u}); engine.tick(200); CHECK(hid.report().mods==2); engine.event({0,false,201}); CHECK(hid.report()==Report{});
	// 取消は別キーの短押しを確定せず、重複取消と範囲外取消も安全に処理する。
	static_assert(!std::is_convertible<Action,Event>::value,"logical output must not be physical input");
	engine.event({0,true,300}); CHECK(!engine.idle()); engine.event({0,true,301,true}); CHECK(engine.idle() && hid.report()==Report{});
	engine.event({0,true,310}); engine.event({2,true,320}); CHECK(hid.report().mods==2 && hid.report().keys[0]==6);
	engine.cancelRange(0,1,321); CHECK(!engine.idle() && hid.report().mods==0 && hid.report().keys[0]==6);
	engine.cancelRange(3,std::numeric_limits<std::size_t>::max(),322); CHECK(!engine.idle());
	engine.cancelAll(323); engine.cancelAll(324); CHECK(engine.idle() && hid.report()==Report{});
	engine.event({1,true,330}); engine.cancelAll(1000); CHECK(engine.idle() && hid.report()==Report{} && layers.resolve(2).usage==6);
	hid.apply(key(4),true); hid.apply(key(4),true); hid.apply(key(4),false); CHECK(hid.report().keys[0]==4); hid.apply(key(4),false);
	for(unsigned i=4;i<11;++i){ hid.apply(key(i),true); } CHECK(hid.report().keys[0]==1); for(unsigned i=4;i<11;++i){ hid.apply(key(i),false); } CHECK(hid.report()==Report{});
	for(unsigned i=0;i<50;++i){ q.push(Report{static_cast<std::uint8_t>(i%2),{}}); } CHECK(q.overflowed()); q.resync(); CHECK(q.front() && q.front()->mods==1); q.pop(); CHECK(!q.front());
	std::cout<<"keyboard tests PASS\n";
}
