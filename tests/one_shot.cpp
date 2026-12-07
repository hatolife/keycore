#include <one_shot.hpp>
#include <keyboard_hid.hpp>
#include <cstdlib>
#define CHECK(x) do { if(!(x)){ std::abort(); } }while(false)
using namespace keycore;
int main(){
	const Action keys[]={key(4),key(5),key(6),transparent(),key(7),key(8)};
	LayerMap map(keys,2,3); OneShot shot; Hid hid;
	CHECK(!shot.arm(0,0,0,100) && !shot.arm(2,32,0,100) && !shot.arm(2,0,0,0));
	CHECK(shot.arm(2,1,0,100) && shot.arm(1,0,10,100));
	CHECK(!shot.take(20,false).mods && shot.pending() && shot.peek().mods==3 && shot.peek().layer==1);
	const auto binding=shot.take(20,true); CHECK(binding.mods==3 && binding.layer==1 && !shot.pending());
	const auto a=binding.decorate(binding.resolve(map,0)); CHECK(a.usage==6 && a.mods==3 && map.resolve(0).usage==4);
	CHECK(binding.resolve(map,1).usage==5);
	hid.apply(key(0,2),true); hid.apply(a,true); CHECK(hid.report().mods==3 && hid.pressed(6)); hid.apply(a,false); CHECK(hid.report().mods==2 && !hid.pressed(6)); hid.apply(key(0,2),false);
	CHECK(shot.arm(0,1,30,100) && shot.arm(0,2,31,100)); map.hold(2,true);
	const auto b=shot.take(32,true); CHECK(b.resolve(map,0).usage==7 && map.resolve(0).usage==7); map.hold(2,false); CHECK(map.resolve(0).usage==4);
	CHECK(shot.arm(2,0,UINT32_MAX-5,10)); shot.tick(3); CHECK(shot.pending()); shot.tick(4); CHECK(!shot.pending());
	CHECK(shot.arm(4,1,100,100)); shot.cancel(); CHECK(!shot.pending() && !shot.take(100,true).layer);
	Action dual=key(4,1); dual.dual=true; CHECK(binding.decorate(dual).mods==1 && !binding.decorate(key(0)).mods);
}
