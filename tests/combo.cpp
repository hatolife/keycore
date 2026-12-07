#include <combo.hpp>
#include <keyboard_hid.hpp>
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
int main(){ testCombo(); std::cout<<"Combo PASS\n"; }
