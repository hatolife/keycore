#include <tap_dance.hpp>
#include <dance_pipeline.hpp>
#include <keyboard_hid.hpp>
#include <vector>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testDance(){
	DanceState states[2]{}; DanceBinding binding{{key(4),key(5),key(6)},key(0,2),3};
	auto resolve=[&](std::size_t k){ if(k==0){ return binding; } return DanceBinding{}; };
	Hid hid; std::vector<Report> reports; auto emit=[&](Action a,bool d){ hid.apply(a,d); reports.push_back(hid.report()); };
	TapDance<decltype(resolve),decltype(emit)> dance(states,2,100,resolve,emit);
	CHECK(dance.event({0,true,0})); CHECK(dance.event({0,false,10})); dance.tick(109); CHECK(reports.empty()); dance.tick(110); CHECK(reports.size()==2 && reports[0].keys[0]==4 && reports[1]==Report{});
	reports.clear(); dance.event({0,true,120}); dance.event({0,false,130}); dance.event({0,true,140}); dance.event({0,false,150}); dance.tick(250); CHECK(reports.size()==2 && reports[0].keys[0]==5);
	reports.clear(); for(unsigned i=0;i<3;++i){ dance.event({0,true,260+20*i}); dance.event({0,false,270+20*i}); } CHECK(reports.size()==2 && reports[0].keys[0]==6);
	reports.clear(); dance.event({0,true,330}); CHECK(!dance.event({1,true,340})); CHECK(hid.report().mods==2); dance.event({0,false,350}); CHECK(hid.report()==Report{});
	reports.clear(); dance.event({0,true,360}); dance.event({0,false,370}); CHECK(!dance.event({1,true,380})); CHECK(reports.size()==2 && reports[0].keys[0]==4);
	reports.clear(); dance.event({0,true,390}); dance.event({0,false,400}); dance.event({0,true,410}); dance.tick(510); CHECK(reports.size()==3 && reports[0].keys[0]==4 && hid.report().mods==2); dance.event({0,false,520,true}); CHECK(hid.report()==Report{});
	reports.clear(); dance.event({0,true,530}); dance.event({0,false,540,true}); dance.tick(650); CHECK(reports.empty());
	dance.event({0,true,0xfffffff0u}); dance.tick(84); CHECK(hid.report().mods==2); dance.event({0,false,85}); CHECK(hid.report()==Report{});
	binding.count=4; CHECK(!dance.event({0,true,100}));
}
void testMultiHold(){
	DanceState states[2]{}; DanceBinding binding{{key(4),key(5),key(6)},key(0,2),3};
	binding.multiHolds={{key(7),key(8)}}; binding.multiHoldMask=3; binding.term=40;
	auto resolve=[&](std::size_t k){ if(k==0){ return binding; } return DanceBinding{}; };
	Hid hid; std::vector<Report> reports; auto emit=[&](Action a,bool d){ hid.apply(a,d); reports.push_back(hid.report()); };
	TapDance<decltype(resolve),decltype(emit)> dance(states,2,100,resolve,emit);
	CHECK(binding.valid()); dance.event({0,true,0}); dance.event({0,false,10}); dance.event({0,true,20}); dance.tick(59); CHECK(reports.empty()); dance.tick(60); CHECK(reports.size()==1 && hid.report().keys[0]==7); dance.event({0,false,61}); CHECK(reports.size()==2 && hid.report()==Report{});
	reports.clear(); dance.event({0,true,70}); dance.event({0,false,80}); dance.event({0,true,90}); dance.event({0,false,100}); dance.event({0,true,110}); CHECK(!dance.event({1,true,120})); CHECK(reports.size()==1 && hid.report().keys[0]==8); dance.event({0,false,121,true}); CHECK(reports.size()==2 && hid.report()==Report{});
	reports.clear(); dance.event({0,true,130}); dance.event({0,false,140}); binding.term=90; binding.multiHolds[0]=key(9); dance.event({0,true,150}); dance.tick(190); CHECK(reports.size()==1 && hid.report().keys[0]==7); dance.event({0,false,191});
	reports.clear(); dance.event({0,true,200}); dance.event({0,false,210}); dance.event({0,true,220}); dance.tick(309); CHECK(reports.empty()); dance.tick(310); CHECK(hid.report().keys[0]==9); dance.event({0,false,311,true}); CHECK(hid.report()==Report{});
	binding.count=2; CHECK(!binding.valid()); binding.multiHoldMask=1; CHECK(binding.valid()); binding.multiHolds[0]=transparent(); CHECK(!binding.valid()); binding.multiHoldMask=0; CHECK(binding.valid()); binding.multiHoldMask=128; CHECK(!binding.valid());
}
// 通常Tap優先を選択しても、Tap Danceの個別Holdと取消処理は変えない。
void testTapOnPressPipeline(){
	using P=TapHoldInterruptPolicy;
	TapState normal[3]{}; DanceState dancing[3]{}; DanceBinding binding{{key(5),key(6),key(7)},key(0,4),3}; binding.term=40;
	auto resolve=[](std::size_t k){ if(k==0){ return Action{4,2,0,true,false}; } return key(8); };
	auto resolveDance=[&](std::size_t k){ if(k==1){ return binding; } return DanceBinding{}; };
	Hid hid; std::vector<Report> reports; auto emit=[&](Action a,bool d){ hid.apply(a,d); reports.push_back(hid.report()); };
	DancePipeline<decltype(resolve),decltype(resolveDance),decltype(emit)> engine(normal,dancing,3,175,100,resolve,resolveDance,emit);
	CHECK(engine.interruptPolicy()==P::HoldOnPress && engine.configureInterruptPolicy(P::TapOnPress));
	engine.event({0,true,10}); engine.event({1,true,11}); CHECK(reports.size()==2 && reports[0].keys[0]==4 && reports[1]==Report{});
	CHECK(!engine.configureInterruptPolicy(P::HoldOnPress)); engine.event({0,false,12}); CHECK(reports.size()==2);
	engine.tick(50); CHECK(reports.size()==2); engine.tick(51); CHECK(reports.size()==3 && hid.report().mods==4);
	engine.event({1,false,52}); CHECK(engine.idle() && hid.report()==Report{});
	reports.clear(); engine.event({0,true,60}); engine.interrupt(); engine.event({2,true,61}); engine.cancelAll(62);
	CHECK(reports.size()==4 && reports[0].keys[0]==4 && reports[2].keys[0]==8 && reports[3]==Report{} && engine.idle());
	CHECK(engine.configureInterruptPolicy(P::HoldOnPress));
}
int main(){ testDance(); testMultiHold(); testTapOnPressPipeline(); std::cout<<"tap dance tests PASS\n"; }
