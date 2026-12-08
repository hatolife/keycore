#include "runtime.hpp"
#include <config_physical_controller.hpp>
#include <mod_tap.hpp>
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Fixture {
	std::array<Action,KeyCount*Layers> map{};
	Master master{map,100,10,30};
	ConfigPhysicalController controller{{ConfigGestureKind::ChordHold,3,100,150},0x3fffffu};
	ConfigPermissionContext context{1,1,true};
	std::uint32_t now=0,raw=0;
	std::size_t row=0;
	Fixture(){ map[0]=key(4); map[1]=modTap(5,2); map[2]=key(6); map[KeysPerSide]=key(7); }
	bool scan(){
		master.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return (raw&(1u<<(row*Cols+c)))!=0; },[](std::size_t){});
		master.tick(now);
		LocalPhysicalSample sample;
		bool result=false;
		if(master.takeLocalPhysical(now,sample)){ LocalPhysicalSample duplicate; CHECK(!master.takeLocalPhysical(now,duplicate)); result=controller.sample(context,sample.raw,sample.stable,sample.now); }
		now+=5; return result;
	}
	void advance(unsigned n){ for(unsigned i=0;i<n;++i){ CHECK(!scan()); } }
	void drain(){ while(master.reports().front()){ master.reports().pop(); } }
};
void testCapture(){
	Fixture f;
	f.raw=1; f.advance(2); CHECK(f.master.report().keys[0]==4); f.drain();
	f.master.requestLocalCapture(3); f.advance(5); CHECK(f.master.report().keys[0]==4);
	f.raw=0; f.advance(7); CHECK(f.master.report()==Report{}); f.drain();
	f.raw=3; f.advance(21); CHECK(f.master.report()==Report{} && !f.master.reports().front()); CHECK(f.scan()); CHECK(f.controller.poll(f.context,f.now));
	CHECK(!f.master.inputsReleased(f.now-5,true));
	// 承認待ち終了後も捕捉したキーの解放は通常処理へ送らない。
	f.master.requestLocalCapture(0); f.advance(5); f.raw=0; f.advance(3); CHECK(f.master.report()==Report{} && !f.master.reports().front()); CHECK(f.master.inputsReleased(f.now-5,true));
	f.raw=1; f.advance(2); CHECK(f.master.report().keys[0]==4); f.raw=0; f.advance(2); CHECK(f.master.report()==Report{}); f.drain();
	// 捕捉対象外のローカルキーと遠隔キーは通常処理を維持する。
	f.master.requestLocalCapture(3); f.advance(5); f.raw=4; f.advance(2); CHECK(f.master.report().keys[0]==6); f.master.remote({KeysPerSide,true,f.now}); CHECK(f.master.report().keys[1]==7); f.master.remote({KeysPerSide,false,f.now}); f.raw=0; f.advance(7); CHECK(f.master.report()==Report{}); f.drain();
	// 許可取消し・対象変更で捕捉済みの押下を通常出力に戻さない。
	f.raw=2; f.advance(2); f.master.requestLocalCapture(4); f.advance(30); CHECK(f.master.report()==Report{} && !f.master.reports().front()); f.raw=0; f.advance(7); CHECK(f.master.report()==Report{}); f.master.requestLocalCapture(0);
	f.raw=2; f.advance(25); CHECK(f.master.report().mods==2); f.raw=0; f.advance(2); CHECK(f.master.report()==Report{});
}
void testGap(){
	Fixture f; f.master.requestLocalCapture(3); f.advance(5); f.raw=1; f.advance(2); CHECK(f.master.report()==Report{}); f.now+=10; f.raw=3; f.advance(2); f.advance(30); CHECK(f.master.report().mods==2 && !f.controller.poll(f.context,f.now));
	f.raw=0; f.advance(7); CHECK(f.master.report()==Report{}); f.drain();
	f.raw=3; f.advance(21); CHECK(f.scan());
}
void testLogicalOutput(){
	Fixture f; f.map[KeysPerSide]=key(4); f.map[KeysPerSide+1]=key(5);
	f.master.requestLocalCapture(3); f.advance(5);
	// 遠隔イベントと同じHID出力はローカル物理承認にならない。
	f.master.remote({0,true,f.now});
	CHECK(f.master.report()==Report{});
	f.master.remote({KeysPerSide,true,f.now}); f.master.remote({KeysPerSide+1,true,f.now});
	CHECK(f.master.report().keys[0]==4 && f.master.report().keys[1]==5);
	f.advance(40); CHECK(!f.controller.poll(f.context,f.now));
	f.master.remote({KeysPerSide,false,f.now,true}); f.master.remote({KeysPerSide+1,false,f.now,true});
	CHECK(f.master.report()==Report{});
}
#ifdef SS44_TAP_DANCE_PREVIEW
void testDanceOutput(){
	std::array<Action,KeyCount*Layers> map{};
	std::array<DanceBinding,KeyCount> bindings{};
	bindings[KeysPerSide].taps={{key(4),key(5),{}}}; bindings[KeysPerSide].hold=key(4,2); bindings[KeysPerSide].count=2;
	Master master(map,100,10,30,bindings.data(),100);
	ConfigPhysicalController controller{{ConfigGestureKind::ChordHold,3,100,150},0x3fffffu};
	ConfigPermissionContext context{1,1,true};
	master.requestLocalCapture(3);
	// Tap Danceが生成したキーと修飾キーを保持しても承認は成立しない。
	for(std::uint32_t now=0;now<=300;now+=5){
		if(now==30){ master.remote({KeysPerSide,true,now}); }
		master.scan(now,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); master.tick(now);
		LocalPhysicalSample sample;
		if(master.takeLocalPhysical(now,sample)){ CHECK(!sample.raw && !sample.stable && !controller.sample(context,sample.raw,sample.stable,sample.now)); }
		if(now>=130){ CHECK(master.report().mods==2 && master.report().keys[0]==4); }
	}
	CHECK(!controller.poll(context,300)); master.remote({KeysPerSide,false,305,true}); CHECK(master.report()==Report{});
}
#endif
void testFreshness(){
	Fixture f; f.master.requestLocalCapture(3);
	auto scan=[&](){ f.master.scan(f.now,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); };
	LocalPhysicalSample sample{1,1,1}; scan(); CHECK(!f.master.takeLocalPhysical(f.now+6,sample) && !sample.raw && !sample.stable);
	CHECK(!f.master.takeLocalPhysical(f.now,sample)); f.now+=5; scan(); CHECK(f.master.takeLocalPhysical(f.now+5,sample));
	f.now+=5; scan(); f.master.requestLocalCapture(0); CHECK(!f.master.takeLocalPhysical(f.now,sample));
	f.master.requestLocalCapture(0x400000u); scan(); CHECK(!f.master.takeLocalPhysical(f.now,sample));
}
void testIndependentPhysicalSample(){
	std::array<Action,KeyCount*Layers> map{}; map[0]=key(4); Master master(map,100,10,30); bool raw=false; std::size_t row=0;
	master.requestLocalCapture(1);
	auto scan=[&](std::uint32_t now){ master.scan(now,1,10,[&](std::size_t r){ row=r; },[&](std::size_t c){ return raw && !row && !c; },[](std::size_t){}); };
	LocalPhysicalSample sample; scan(0); CHECK(master.takeLocalPhysical(0,sample) && !sample.raw && !sample.stable);
	scan(5); scan(10); raw=true; scan(11); scan(12);
	CHECK(master.takeLocalPhysical(12,sample) && sample.raw==1 && !sample.stable && master.report()==Report{});
	scan(17); scan(21); CHECK(master.takeLocalPhysical(21,sample) && sample.raw==1 && sample.stable==1);
	raw=false; scan(22); scan(23); CHECK(master.takeLocalPhysical(23,sample) && !sample.raw && sample.stable==1);
	CHECK(!master.inputsReleased(23,true)); scan(28); scan(32); scan(37); scan(42); CHECK(master.inputsReleased(42,true));
	master.requestLocalCapture(0); raw=true; scan(43); scan(44); CHECK(master.report().keys[0]==4);
	// 捕捉開始前に通常出力へ渡した押下は、変更後も通常の解放を維持する。
	master.requestLocalCapture(1); raw=false; scan(45); scan(46); CHECK(master.report()==Report{});
	for(unsigned t=50;t<=65;t+=5){ scan(t); }
	// 捕捉中の短い生入力を通常の短い時間で確定しない。
	raw=true; scan(66); scan(67); raw=false; scan(68); scan(69); CHECK(master.takeLocalPhysical(69,sample) && !sample.raw && !sample.stable);
}
int main(){
	testIndependentPhysicalSample(); testCapture(); testGap(); testLogicalOutput(); testFreshness();
#ifdef SS44_TAP_DANCE_PREVIEW
	testDanceOutput();
#endif
	std::cout<<"SS44 local capture tests PASS\n";
}
