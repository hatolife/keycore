#include <config_gesture.hpp>
#include <cstdlib>
#include <iostream>
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Fixture {
	ConfigGesture gesture;
	std::uint32_t now=0xfffffff0u,generation=1;
	bool eligible=true;
	explicit Fixture(ConfigGestureSpec spec):gesture(spec,0x0f){}
	bool sample(std::uint32_t raw,std::uint32_t stable){ const bool result=gesture.sample(generation,eligible,raw,stable,now); now+=5; return result; }
	void release(){ for(unsigned i=0;i<5;++i){ CHECK(!sample(0,0)); } }
	void hold(std::uint32_t keys,unsigned samples){ for(unsigned i=0;i<samples;++i){ CHECK(!sample(keys,keys)); } }
};
void testGestures(){
	Fixture hold({ConfigGestureKind::ChordHold,3,3000,150}); CHECK(hold.gesture.valid());
	hold.hold(3,700); hold.release(); CHECK(!hold.sample(1,0)); CHECK(!hold.sample(3,1)); CHECK(!hold.sample(3,3)); hold.hold(3,599); CHECK(hold.sample(3,3)); hold.hold(3,700);
	hold.release(); CHECK(!hold.sample(3,3)); hold.hold(3,599); CHECK(hold.sample(3,3));
	Fixture chord({ConfigGestureKind::Chord,3,0,150}); chord.release(); CHECK(!chord.sample(1,1)); CHECK(chord.sample(3,3)); chord.hold(3,50); chord.release(); CHECK(chord.sample(3,3));
	Fixture single({ConfigGestureKind::SingleHold,1,100,0}); single.release(); CHECK(!single.sample(1,0)); CHECK(!single.sample(1,1)); single.hold(1,19); CHECK(single.sample(1,1));
}
void testDenials(){
	for(unsigned mode=0;mode<8;++mode){
		Fixture f({ConfigGestureKind::ChordHold,3,100,50}); f.release(); CHECK(!f.sample(1,1));
		if(mode==0){ f.now+=6; }
		if(mode==1){ ++f.generation; }
		if(mode==2){ f.eligible=false; CHECK(!f.sample(3,3)); f.eligible=true; }
		if(mode==3){ CHECK(!f.sample(7,7)); }
		if(mode==4){ f.hold(1,11); }
		if(mode==5){ CHECK(!f.sample(2,2)); }
		if(mode==6){ CHECK(!f.sample(3,3)); CHECK(!f.sample(1,3)); }
		if(mode==7){ f.gesture.reset(); }
		f.hold(3,50); f.release(); CHECK(!f.sample(3,3)); f.hold(3,19); CHECK(f.sample(3,3));
	}
	for(auto spec:{ConfigGestureSpec{ConfigGestureKind::SingleHold,3,100,0},ConfigGestureSpec{ConfigGestureKind::Chord,1,0,150},ConfigGestureSpec{ConfigGestureKind::ChordHold,16,3000,150},ConfigGestureSpec{ConfigGestureKind::ChordHold,3,99,150},ConfigGestureSpec{ConfigGestureKind::Chord,3,0,501},ConfigGestureSpec{static_cast<ConfigGestureKind>(99),3,100,150}}){ Fixture f(spec); CHECK(!f.gesture.valid()); f.release(); f.hold(3,50); }
}
int main(){ testGestures(); testDenials(); std::cout<<"configuration gesture tests PASS\n"; }
