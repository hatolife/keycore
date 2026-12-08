#include <debounce.hpp>
#include <keyboard_hid.hpp>
#include <mod_tap.hpp>
#include <layer_tap.hpp>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <type_traits>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// Tap優先の割込みでは、後続キーより先にTapを一度だけ出力する。
void testTapOnPress(){
	using P=TapHoldInterruptPolicy;
	Action map[]={modTap(4,2),layerTap(5,1),key(6),transparent(),transparent(),key(7)};
	LayerMap layers(map,3,2); Hid hid; TapState states[3]{}; std::vector<Report> reports;
	auto resolve=[&](std::size_t i){ return layers.resolve(i); };
	auto emit=[&](Action a,bool down){ layers.hold(a.layer,down); hid.apply(a,down); reports.push_back(hid.report()); };
	TapHold<decltype(resolve),decltype(emit)> engine(states,3,175,resolve,emit);
	CHECK(engine.interruptPolicy()==P::HoldOnPress && !engine.configureInterruptPolicy(static_cast<P>(255)));
	CHECK(engine.configureInterruptPolicy(P::TapOnPress) && engine.interruptPolicy()==P::TapOnPress);
	engine.event({0,true,10}); engine.event({0,true,20}); CHECK(reports.empty()); CHECK(!engine.configureInterruptPolicy(P::HoldOnPress));
	engine.event({2,true,184}); CHECK(reports.size()==3 && reports[0].keys[0]==4 && reports[1]==Report{} && reports[2].keys[0]==6 && !reports[2].mods);
	engine.tick(1000); engine.interrupt(); engine.event({0,false,1001}); CHECK(reports.size()==3 && !engine.idle()); engine.event({2,false,1002}); CHECK(engine.idle() && hid.report()==Report{});
	// 境界以上の長押しは従来通りHoldになり、修飾を先に出力する。
	reports.clear(); engine.event({0,true,1100}); engine.event({2,true,1275}); CHECK(reports.size()==2 && reports[0].mods==2 && reports[1].mods==2 && reports[1].keys[0]==6);
	engine.cancelAll(1276); CHECK(engine.idle() && hid.report()==Report{});
	// Layer Tapも先にTapを出すため、後続キーを元レイヤーで解決する。
	reports.clear(); engine.event({1,true,1300}); engine.event({2,true,1301}); CHECK(reports.size()==3 && reports[0].keys[0]==5 && reports[2].keys[0]==6); engine.cancelAll(1302); CHECK(engine.idle() && hid.report()==Report{});
	// 明示割込みと重複割込み、時間周回、通信断で余分な論理出力を行わない。
	reports.clear(); engine.event({0,true,0xfffffff0u}); engine.tick(20); engine.interrupt(); engine.interrupt(); engine.tick(200); CHECK(reports.size()==2 && reports[0].keys[0]==4 && reports[1]==Report{});
	engine.cancelAll(201); CHECK(engine.idle() && reports.size()==2); engine.event({0,true,210}); engine.cancelAll(220); CHECK(reports.size()==2 && engine.idle());
	CHECK(engine.configureInterruptPolicy(P::HoldOnPress)); reports.clear(); engine.event({0,true,300}); engine.event({2,true,301}); CHECK(reports.size()==2 && reports[0].mods==2 && reports[1].mods==2); engine.cancelAll(302); CHECK(engine.idle());
}
int main(){
	testTapOnPress();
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
