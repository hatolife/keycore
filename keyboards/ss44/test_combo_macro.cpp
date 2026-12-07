#include "combo_macro_preview.hpp"
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Fixture {
	std::array<Action,KeyCount*Layers> map{};
	std::array<DanceBinding,KeyCount> dances{};
	Master master;
	bool raw[Rows][Cols]{};
	Fixture():master(map,175,10,60,dances.data(),100){
		for(std::size_t i=0;i<KeyCount;++i){ map[i]=key(static_cast<std::uint8_t>(4+i)); }
		map[KeysPerSide+4]=layerTap(55,1); map[KeyCount+2]=key(80);
		dances[KeysPerSide+3].taps={{key(90),key(91),{}}}; dances[KeysPerSide+3].count=2;
		scan(0); scan(5); master.macroConnection(true);
	}
	void scan(std::uint32_t now){ std::size_t row=0; master.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t c){ return raw[row][c]; },[](std::size_t){}); }
	void drain(){ while(master.reports().front()){ master.reports().pop(); } }
	void remote(std::size_t k,bool down,std::uint32_t now,bool cancel=false){ master.remote({KeysPerSide+k,down,now,cancel}); }
	bool has(unsigned usage){ for(const auto u:master.report().keys){ if(u==usage){ return true; } } return false; }
};
void testCombo(){
	Fixture f; auto& m=f.master;
	const ComboRule rules[]={{(1ull<<2)|(1ull<<KeysPerSide),1,key(70,2)},{(1ull<<2)|(1ull<<KeysPerSide),2,key(71)}};
	CHECK(!m.configureCombo(rules,2,30,5,false,true)); CHECK(!m.configureCombo(rules,2,30,5,true,false)); CHECK(m.configureCombo(rules,2,30,5,true,true));
	f.raw[0][2]=true; f.scan(6); f.scan(11); CHECK(m.report()==Report{} && !m.inputsReleased(11,true));
	f.remote(0,true,12); CHECK(f.has(70) && m.report().mods==2 && !f.has(6));
	f.remote(0,false,13,true); CHECK(m.report()==Report{}); f.raw[0][2]=false; f.scan(14); f.scan(19); f.scan(24); f.drain(); CHECK(m.inputsReleased(24,true));
	f.remote(4,true,25); f.raw[0][2]=true; f.scan(26); f.scan(31); f.remote(0,true,32); CHECK(f.has(71));
	f.remote(0,false,33); f.remote(4,false,34); f.raw[0][2]=false; f.scan(35); f.scan(40); f.drain(); CHECK(m.report()==Report{});
	f.remote(0,true,45); m.tick(74); CHECK(m.report()==Report{}); m.tick(75); CHECK(f.has(26)); f.remote(0,false,76); f.drain();
	// 解放済みの右側Danceも切断時に取消される。
	f.remote(3,true,80); f.remote(3,false,81); CHECK(!m.reports().front()); f.remote(3,false,82,true); m.tick(200); CHECK(!m.reports().front());
}
void testMacro(){
	Fixture f; auto& m=f.master;
	const MacroStep steps[]={{MacroOp::Press,4,2},{MacroOp::Wait,0,0,10},{MacroOp::Press,8},{MacroOp::Release,8},{MacroOp::Release,4,2}};
	CHECK(!m.configureMacro(KeysPerSide+1,steps,5,5,false,true)); CHECK(m.configureMacro(KeysPerSide+1,steps,5,5,true,true));
	const ComboRule overlap{(1ull<<1)|(1ull<<(KeysPerSide+1)),1,key(70)}; CHECK(!m.configureCombo(&overlap,1,30,5,true,true));
	f.raw[0][0]=true; f.scan(6); f.scan(11); f.drain(); CHECK(f.has(4));
	f.remote(1,true,12); f.remote(1,false,13); m.tickMacro(13,true); CHECK(f.has(4) && m.report().mods==2); m.tickMacro(14,true); // 未送信レポートが残る間は進まない。
	f.drain(); m.tickMacro(15,true); m.tickMacro(24,true); CHECK(!f.has(8)); m.tickMacro(25,false); CHECK(!f.has(8)); m.tickMacro(26,true); CHECK(f.has(8));
	f.remote(1,false,27,true); CHECK(f.has(4) && !f.has(8) && !m.report().mods); f.raw[0][0]=false; f.scan(28); f.scan(33); f.scan(38); f.drain(); CHECK(m.inputsReleased(38,true));
	m.macroConnection(false); f.remote(1,true,39); m.macroConnection(true); m.tickMacro(40,true); CHECK(m.report()==Report{}); f.remote(1,false,41);
	f.remote(1,true,42); m.tickMacro(42,true); CHECK(f.has(4)); m.macroConnection(false); CHECK(m.report()==Report{}); f.remote(1,false,43); f.drain();
}
void testPresenceAndTimeout(){
	Fixture f; auto& m=f.master;
	const MacroStep steps[]={{MacroOp::Press,70},{MacroOp::Wait,0,0,500},{MacroOp::Release,70}};
	CHECK(m.configureMacro(2,steps,3,5,true,true));
	// 捕捉された物理承認キーをマクロ起動へ転送しない。
	m.beginConditionalPresence(1u<<2); m.phaseConditionalPresence(true,false);
	f.raw[0][2]=true; f.scan(6); f.scan(11); m.tickMacro(11,true); CHECK(m.conditionalPresenceSeen()==(1u<<2) && m.report()==Report{});
	m.phaseConditionalPresence(true,true); f.raw[0][2]=false; f.scan(12); f.scan(17); m.endConditionalPresence(true,false); m.tickMacro(17,true); CHECK(!m.reports().front());
	f.scan(22); CHECK(m.configureMacro(KeysPerSide+1,steps,3,22,true,true));
	auto frame=[&](std::uint32_t now,bool down){ Frame req,resp; CHECK(m.poll(now,req)); resp.kind=SplitKind::State; resp.sequence=req.sequence; resp.keys[1]=down; CHECK(m.receive(resp,now)); };
	frame(25,true); m.tickMacro(25,true); CHECK(f.has(70)); f.drain(); frame(30,false); m.tickMacro(30,true);
	LocalPhysicalSample sample; f.scan(31); CHECK(m.localPresenceSample(31,sample) && !sample.raw && !sample.stable);
	m.tick(90); CHECK(m.report()==Report{}); f.drain();
}
void testDefaults(){
	std::array<Action,KeyCount*Layers> map{}; map[KeysPerSide+1]=key(4);
	Master master(map,175,10,60,nullptr,175,&previewInputExtensions());
	master.macroConnection(true); master.remote({KeysPerSide+1,true,0}); master.tickMacro(0,true); CHECK(master.report().keys[0]==105);
	master.macroConnection(false); CHECK(master.report()==Report{});
	auto bad=previewInputExtensions(); bad.macroKey=KeysPerSide;
	Master rejected(map,175,10,60,nullptr,175,&bad); rejected.macroConnection(true); rejected.remote({KeysPerSide+1,true,0}); CHECK(rejected.report().keys[0]==4);
}
int main(){ testCombo(); testMacro(); testPresenceAndTimeout(); testDefaults(); std::cout<<"SS44 Combo/Macro PASS\n"; }
