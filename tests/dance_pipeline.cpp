#include <dance_pipeline.hpp>
#include <keyboard_hid.hpp>
#include <layer_tap.hpp>
#include <mod_tap.hpp>
#include <vector>
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testPipeline(){
	Action map[]={layerTap(4,1),key(5),key(6),modTap(7,2),transparent(),key(8),key(9),transparent()};
	LayerMap layers(map,4,2); Hid hid; std::vector<Report> reports; TapState normal[4]{}; DanceState dancing[4]{};
	auto resolve=[&](std::size_t i){ return layers.resolve(i); };
	auto resolveDance=[&](std::size_t i){ if(i==1){ const auto a=resolve(i); return DanceBinding{{a,key(10),Action{}},momentary(1),2}; } return DanceBinding{}; };
	auto emit=[&](Action a,bool down){ layers.hold(a.layer,down); hid.apply(a,down); reports.push_back(hid.report()); };
	DancePipeline<decltype(resolve),decltype(resolveDance),decltype(emit)> p(normal,dancing,4,175,100,resolve,resolveDance,emit);
	CHECK(p.idle()); p.event({0,true,0}); p.event({1,true,10}); p.event({0,false,20}); p.event({1,false,30}); CHECK(!p.idle()); p.tick(130); CHECK(p.idle()); CHECK(reports[reports.size()-2].keys[0]==8 && hid.report()==Report{});
	p.event({1,true,140}); p.event({2,true,150}); CHECK(hid.report().keys[0]==9); p.event({1,false,160}); CHECK(hid.report().keys[0]==9); p.event({2,false,170}); CHECK(p.idle() && hid.report()==Report{});
	p.event({3,true,180}); p.event({1,true,190}); CHECK(hid.report().mods==2); p.event({1,false,200}); p.event({3,false,210}); p.tick(300); CHECK(p.idle() && hid.report()==Report{});
	p.event({1,true,310}); p.event({1,false,320}); const auto n=reports.size(); p.cancelRange(1,1,321); p.tick(500); CHECK(p.idle() && reports.size()==n);
	p.event({1,true,510}); p.tick(610); p.event({2,true,611}); CHECK(hid.report().keys[0]==9); p.cancelRange(1,std::numeric_limits<std::size_t>::max(),612); CHECK(p.idle() && hid.report()==Report{});
	p.event({2,true,620}); p.event({2,true,621}); p.event({2,false,622}); CHECK(p.idle() && hid.report()==Report{});
	// 設定変更や通信断に備え、保留Dance・通常Hold・レイヤーを一括取消する。
	p.event({1,true,623}); p.event({1,false,624}); const auto pending=reports.size();
	p.cancelAll(625); p.cancelAll(626); p.tick(629); CHECK(p.idle() && reports.size()==pending && hid.report()==Report{});
	p.event({1,true,630}); p.event({1,false,640}); p.event({1,true,650}); p.event({1,false,660}); CHECK(p.idle() && reports[reports.size()-2].keys[0]==10);
	p.event({1,true,670}); p.tick(770); p.event({2,true,771}); CHECK(hid.report().keys[0]==9);
	p.cancelAll(772); CHECK(p.idle() && hid.report()==Report{} && layers.resolve(2).usage==6);
}
int main(){ testPipeline(); std::cout<<"dance pipeline tests PASS\n"; }
