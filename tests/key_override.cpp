#include <key_override.hpp>
#include <keyboard_hid.hpp>
#include <cstdlib>
#define CHECK(x) do { if(!(x)){ std::abort(); } }while(false)
using namespace keycore;
int main(){
	KeyOverride<8> override; Hid hid; auto emit=[&](Action a,bool down){ hid.apply(a,down); };
	const KeyOverrideRule rules[]={{4,3,4,2,5,8,2},{4,2,0,2,6,0,3},{7,2,0,2,8,0,3}};
	CHECK(validKeyOverride(rules[0])); auto invalid=rules[0]; invalid.suppress=16; CHECK(!validKeyOverride(invalid));
	CHECK(!override.press(0,key(4),3,1,&invalid,1,emit) && override.idle());
	hid.apply(key(0,3),true); CHECK(override.press(0,key(4),3,1,rules,3,emit));
	CHECK(hid.pressed(5) && !hid.pressed(4) && override.effectiveMods(hid.report().mods)==9); CHECK(!override.inputMods());
	CHECK(!override.press(0,key(7),3,1,rules,3,emit)); CHECK(override.press(1,key(7),3,1,rules,3,emit) && hid.pressed(8));
	hid.apply(key(0,3),false); CHECK(override.effectiveMods(hid.report().mods)==8);
	CHECK(override.release(0,emit) && !hid.pressed(5) && hid.pressed(8) && !override.effectiveMods(hid.report().mods));
	CHECK(override.release(1,emit) && override.idle());
	hid.apply(key(0,6),true); CHECK(override.press(0,key(4),6,1,rules,3,emit) && hid.pressed(6));
	CHECK(override.press(1,key(4),6,0,rules,3,emit)); override.cancelRange(0,1,emit); CHECK(hid.pressed(6) && override.effectiveMods(hid.report().mods)==4);
	override.cancelRange(1,999,emit); CHECK(!hid.pressed(6) && override.effectiveMods(hid.report().mods)==6); hid.apply(key(0,6),false);
	CHECK(override.press(2,key(4),0,1,rules,3,emit) && hid.pressed(4)); override.cancelRange(0,8,emit); CHECK(override.idle() && hid.report()==Report{});
	CHECK(!override.release(2,emit) && !override.press(8,key(4),0,0,rules,3,emit));
	CHECK(override.press(0,key(4,3),0,1,rules,3,emit) && override.inputMods()==3 && hid.report().mods==11);
	CHECK(override.release(0,emit) && !override.inputMods() && hid.report()==Report{});
}
