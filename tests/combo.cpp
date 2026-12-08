#include <combo.hpp>
#include <keyboard_hid.hpp>
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
void testCombo(){
	Combo c; Hid hid; std::vector<Event> physical; unsigned outputs=0;
	const ComboRule rules[]={{(1ull<<2)|(1ull<<30),1,key(40,2)},{(1ull<<3)|(1ull<<4)|(1ull<<5),1,key(41)},{(1ull<<2)|(1ull<<30),2,key(42)}};
	auto forward=[&](Event e){ physical.push_back(e); hid.apply(key(static_cast<std::uint8_t>(4+e.key)),e.down); };
	auto emit=[&](Action a,bool down){ ++outputs; hid.apply(a,down); };
	auto event=[&](std::size_t key,bool down,std::uint32_t now,unsigned layer=0,bool cancel=false){ c.event({key,down,now,cancel},layer,forward,emit); };
	CHECK(c.configure(rules,3,30)); event(2,true,0); CHECK(physical.empty() && !c.idle()); event(2,true,1); event(30,true,29); CHECK(outputs==1 && hid.pressed(40) && hid.report().mods==2 && physical.empty());
	event(30,false,30); CHECK(outputs==2 && !hid.pressed(40)); event(2,false,31); CHECK(c.idle() && physical.empty() && hid.report()==Report{});
	event(2,true,100); c.tick(130,0,forward); CHECK(physical.size()==1 && physical.back().ms==130 && hid.pressed(6)); event(30,true,131); CHECK(physical.size()==2 && outputs==2); event(2,false,132); event(30,false,133); CHECK(c.idle() && hid.report()==Report{});
	physical.clear(); event(2,true,200); event(2,false,201); CHECK(physical.size()==2 && physical[0].down && !physical[1].down && physical[0].ms==201);
	physical.clear(); event(2,true,300); event(1,true,301); CHECK(physical.size()==2 && physical[0].key==2 && physical[1].key==1); c.cancelAll(302,forward,emit); CHECK(c.idle() && physical[2].cancel && physical[3].cancel && hid.report()==Report{});
	physical.clear(); event(3,true,400); event(4,true,401); event(4,false,402,0,true); CHECK(physical.empty() && outputs==2); event(3,false,403); CHECK(c.idle() && physical.empty());
	event(2,true,500,1); event(30,true,501,1); CHECK(hid.pressed(42)); event(30,false,502,1,true); CHECK(!hid.pressed(42)); event(2,false,503,1); CHECK(c.idle() && physical.empty());
	event(2,true,UINT32_MAX-10); event(30,true,5); CHECK(hid.pressed(40)); c.cancelAll(6,forward,emit); CHECK(c.idle() && hid.report()==Report{});
	event(2,true,700); c.tick(701,1,forward); CHECK(physical.size()==1 && physical[0].key==2); event(2,false,702,1); CHECK(c.idle());
	const ComboRule bad[]={{3,1,key(5)},{6,1,key(7)}}; CHECK(!c.configure(bad,2,30) && !c.configure(rules,3,101));
	event(3,true,800); event(4,true,801); event(5,true,802); CHECK(hid.pressed(41)); CHECK(!c.configure(nullptr,0,30)); c.cancelAll(803,forward,emit); CHECK(hid.report()==Report{} && c.idle());
}
// 最大4キーの全押下順・全解放順と期限境界を検証する。
void testComboPermutations(){
	for(std::size_t count=2;count<=4;++count){
		std::array<std::size_t,4> press{{0,1,32,63}};
		std::uint64_t mask=0;
		for(std::size_t i=0;i<count;++i){ mask|=std::uint64_t{1}<<press[i]; }
		const ComboRule rule{mask,1,key(100,2)};
		do{
			std::array<std::size_t,4> release{{0,1,32,63}};
			do{
				Combo c; Hid hid; std::vector<Event> physical; std::vector<bool> logical;
				auto forward=[&](Event e){ physical.push_back(e); };
				auto emit=[&](Action a,bool down){ CHECK(a.usage==100 && a.mods==2); logical.push_back(down); hid.apply(a,down); };
				CHECK(c.configure(&rule,1,30));
				for(std::size_t i=0;i<count;++i){ c.event({press[i],true,static_cast<std::uint32_t>(i==count-1?29:i)},0,forward,emit); }
				CHECK(logical.size()==1 && logical[0] && hid.pressed(100) && physical.empty());
				for(std::size_t i=0;i<count;++i){ c.event({release[i],false,static_cast<std::uint32_t>(30+i)},0,forward,emit); CHECK(logical.size()==2 && !logical[1] && hid.report()==Report{}); }
				CHECK(c.idle() && physical.empty());
			}while(std::next_permutation(release.begin(),release.begin()+count));
		}while(std::next_permutation(press.begin(),press.begin()+count));
		for(std::uint32_t last: {29u,30u,31u}){
			Combo c; std::vector<Event> physical; unsigned outputs=0;
			auto forward=[&](Event e){ physical.push_back(e); };
			auto emit=[&](Action,bool){ ++outputs; };
			CHECK(c.configure(&rule,1,30));
			for(std::size_t i=0;i<count;++i){ c.event({press[i],true,static_cast<std::uint32_t>(i==count-1?last:i)},0,forward,emit); }
			if(last<30){ CHECK(outputs==1 && physical.empty()); }else{ CHECK(outputs==0 && physical.size()==count); for(const auto& e:physical){ CHECK(e.ms==last && e.down); } }
			c.cancelAll(last+1,forward,emit); CHECK(c.idle());
			CHECK(last<30?outputs==2:outputs==0 && physical.size()==2*count);
		}
	}
}
// 判定中の各キーの取消と、抑止が残っている間の別組合せを検証する。
void testComboCancellationAndOverlap(){
	const ComboRule rules[]={{7,1,key(100)},{24,1,key(101)}};
	for(std::size_t pending=1;pending<=2;++pending){
		for(std::size_t cancelled=0;cancelled<pending;++cancelled){
			Combo c; std::vector<Event> physical; unsigned outputs=0;
			auto forward=[&](Event e){ physical.push_back(e); };
			auto emit=[&](Action,bool){ ++outputs; };
			CHECK(c.configure(rules,2,30));
			for(std::size_t i=0;i<pending;++i){ c.event({i,true,static_cast<std::uint32_t>(i)},0,forward,emit); }
			c.event({cancelled,false,30,true},0,forward,emit);
			for(std::size_t i=0;i<pending;++i){ c.event({i,false,31},0,forward,emit); }
			CHECK(c.idle() && physical.empty() && outputs==0);
		}
	}
	Combo c; Hid hid; std::vector<Event> physical;
	auto forward=[&](Event e){ physical.push_back(e); hid.apply(key(static_cast<std::uint8_t>(4+e.key)),e.down); };
	auto emit=[&](Action a,bool down){ hid.apply(a,down); };
	CHECK(c.configure(rules,2,30));
	for(std::size_t i=0;i<3;++i){ c.event({i,true,static_cast<std::uint32_t>(i)},0,forward,emit); }
	CHECK(hid.pressed(100)); c.event({0,false,3},0,forward,emit); CHECK(!hid.pressed(100));
	c.event({3,true,4},0,forward,emit); c.event({4,true,5},0,forward,emit);
	CHECK(!hid.pressed(101) && hid.pressed(7) && hid.pressed(8));
	c.event({0,true,6},0,forward,emit); CHECK(hid.pressed(4));
	c.cancelAll(7,forward,emit); CHECK(c.idle() && hid.report()==Report{});
	CHECK(physical.size()==6);
	for(std::size_t i=3;i<physical.size();++i){ CHECK(!physical[i].down && physical[i].cancel); }
}
int main(){ testCombo(); testComboPermutations(); testComboCancellationAndOverlap(); std::cout<<"Combo PASS\n"; }
