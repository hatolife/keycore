#include <tap_dance.hpp>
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
int main(){ testDance(); std::cout<<"tap dance tests PASS\n"; }
