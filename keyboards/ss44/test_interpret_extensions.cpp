#include "runtime.hpp"
#include "default_keymap.hpp"
#include "one_shot_override_preview.hpp"
#ifdef SS44_COMBO_MACRO_PREVIEW
#include "combo_macro_preview.hpp"
#endif
#ifdef SS44_COMPACT_HISTORY_TEST
#include "history_compact_runtime.hpp"
#endif
#include <mod_tap.hpp>
#include <cstdlib>
#include <iostream>
using namespace ss44;
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
struct Fixture {
	std::array<Action,KeyCount*Layers> map{};
	std::array<DanceBinding,KeyCount> dance{};
	Master master;
	Fixture():master(map,100,10,60,dance.data(),50){
		map[22]=key(4); map[23]=key(4); map[24]=key(0,2); map[25]=modTap(4,1); map[26]=key(6); map[27]=key(9); map[KeyCount+22]=key(7);
		dance[28]={{key(4),key(5),{}},key(4,4),2};
		scan(0); scan(5);
	}
	void scan(std::uint32_t now){ master.scan(now,5,[](std::size_t){},[](std::size_t){ return false; },[](std::size_t){}); }
	void drain(){ while(master.reports().front()){ master.reports().pop(); } }
	void event(std::size_t key,bool down,std::uint32_t t,bool cancel=false){ master.remote({key,down,t,cancel}); }
	void tap(std::size_t key,std::uint32_t t){ event(key,true,t); event(key,false,t+1); }
	bool has(unsigned usage){ for(auto u:master.report().keys){ if(u==usage){ return true; } } return false; }
};
void testOneShotAndOverride(){
	Fixture f; auto& m=f.master;
	const OneShotTrigger triggers[]={{30,2,0,100},{31,0,1,100}};
	const KeyOverrideRule rules[]={{4,2,0,2,8,0,1},{7,2,0,2,9,0,2},{4,1,0,1,10,8,1},{6,8,0,8,11,0,1}};
	CHECK(!m.configureOneShot(triggers,2,5,false,true)); CHECK(m.configureOneShot(triggers,2,5,true,true)); CHECK(m.configureOverride(rules,4,5,true,true));
	f.tap(30,6); CHECK(m.report()==Report{} && !m.inputsReleased(7,true));
	f.event(22,true,8); CHECK(f.has(8) && !f.has(4) && !m.report().mods);
#ifdef SS44_NKRO_PREVIEW
	CHECK(!m.nkroSnapshot()[0] && (m.nkroSnapshot()[2]&1) && !(m.nkroSnapshot()[1]&16));
#endif
	f.event(22,false,9); CHECK(m.report()==Report{}); f.event(22,true,10); CHECK(f.has(4)); f.event(22,false,11); f.drain();
	// 一時レイヤーと修飾を合成し、そのレイヤー条件のOverrideを使う。
	f.tap(30,12); f.tap(31,14); f.event(22,true,16); CHECK(f.has(9) && !m.report().mods); f.event(22,false,17); CHECK(m.report()==Report{}); f.drain();
	// 同一Usageを出す二つの物理キーを個別に解放する。
	f.event(24,true,18); f.event(22,true,19); f.event(23,true,20); CHECK(f.has(8) && !m.report().mods);
	f.event(22,false,21); CHECK(f.has(8)); f.event(23,false,22); CHECK(!f.has(8) && m.report().mods==2); f.event(24,false,23); CHECK(m.report()==Report{}); f.drain();
	// 置換が強制した修飾は次のOverride条件にしない。
	f.event(25,true,24); m.tick(124); CHECK(m.report().mods==1); f.event(22,true,125); CHECK(f.has(10) && m.report().mods==8);
	f.event(26,true,126); CHECK(f.has(6) && !f.has(11)); f.event(26,false,127); f.event(22,false,128); CHECK(m.report().mods==1); f.event(25,false,129); CHECK(m.report()==Report{}); f.drain();
	// Danceは予約を消費せず、次の通常キーへ適用する。
	f.tap(30,130); f.tap(28,132); m.tick(183); CHECK(m.report()==Report{}); f.drain(); f.event(22,true,184); CHECK(f.has(8)); f.event(22,false,185); f.drain();
	f.tap(30,186); m.tick(286); f.event(22,true,287); CHECK(f.has(4)); f.event(22,false,288); f.drain();
	f.tap(30,289); f.event(29,false,291,true); f.event(22,true,292); CHECK(f.has(4)); f.event(22,false,293); f.drain();
	f.tap(30,294); m.beginConditionalPresence(1); m.endConditionalPresence(false,false); f.event(22,true,296); CHECK(f.has(4)); f.event(22,false,297); f.drain();
	// 接続世代失効で予約を破棄し、押下中のトリガーの重複イベントでは再予約しない。
	f.event(30,true,298); m.cancelOneShot(); f.event(30,true,299); f.event(30,false,300);
	f.event(22,true,301); CHECK(f.has(4) && !f.has(8)); f.event(22,false,302); f.drain();
	f.tap(30,303); f.event(22,true,305); CHECK(f.has(8)); f.event(22,false,306); f.drain();
}
void testOneShotConsumption(){
	Fixture f; auto& m=f.master;
	const OneShotTrigger triggers[]={{30,2,0,100},{31,4,0,100},{32,0,1,100}};
	CHECK(m.configureOneShot(triggers,3,5,true,true));
	// 修飾のみ・Mod Tap短押しは予約を消費せず、通常キーの解放まで修飾を保持する。
	f.tap(30,6); f.tap(31,8); f.tap(24,10); f.tap(25,12); f.drain();
	f.event(22,true,14); CHECK(f.has(4) && m.report().mods==6);
	f.event(23,true,15); f.event(22,false,16); CHECK(f.has(4) && !m.report().mods);
	f.event(23,false,17); CHECK(m.report()==Report{}); f.drain();
	// Mod Tap長押しの修飾と合成し、一方の解放で他方の修飾を消さない。
	f.tap(30,18); f.event(25,true,20); f.event(22,true,21);
	CHECK(f.has(4) && m.report().mods==3); f.event(22,false,22); CHECK(m.report().mods==1);
	f.event(25,false,23); CHECK(m.report()==Report{}); f.drain();
	// 一時レイヤーで通常キーを解決し、次のキーは基底レイヤーへ戻る。
	f.tap(32,24); f.event(22,true,26); f.event(23,true,27); CHECK(f.has(7) && f.has(4));
	f.event(22,false,28); CHECK(!f.has(7) && f.has(4)); f.event(23,false,29); f.drain();
	// 再押下はロックせず期限を更新する。期限到達後は予約を消費しない。
	f.tap(30,30); f.tap(30,90); f.event(22,true,189); CHECK(m.report().mods==2);
	f.event(22,false,190); f.drain(); f.event(22,true,191); CHECK(!m.report().mods); f.event(22,false,192); f.drain();
	f.tap(30,193); f.event(22,true,293); CHECK(!m.report().mods); f.event(22,false,294); f.drain();
	// 予約中は設定変更を拒否し、期限切れ後は設定変更が可能になる。
	f.tap(30,295); f.scan(300); f.scan(305); CHECK(!m.configureOneShot(nullptr,0,305,true,true));
	m.tick(395); f.scan(395); f.scan(400); CHECK(m.configureOneShot(nullptr,0,400,true,true));
	f.tap(30,401); f.event(22,true,403); CHECK(f.has(4) && !m.report().mods); f.event(22,false,404);
}
void testOneShotPhysicalEvidence(){
	Fixture f; auto& m=f.master;
	const OneShotTrigger trigger{30,2,0,1000};
	CHECK(m.configureOneShot(&trigger,1,5,true,true));
	// 右側の予約・論理HID出力は左側の承認サンプルに混入しない。
	m.requestLocalCapture(3); m.beginConditionalPresence(3); m.phaseConditionalPresence(true,false);
	f.tap(30,6); f.event(22,true,8); CHECK(f.has(4) && m.report().mods==2);
	f.scan(10); LocalPhysicalSample sample;
	CHECK(m.localPresenceSample(10,sample) && !sample.raw && !sample.stable);
	CHECK(m.takeLocalPhysical(10,sample) && !sample.raw && !sample.stable);
	CHECK(!m.conditionalPresenceSeen());
	f.event(22,false,11); m.endConditionalPresence(false,false); m.requestLocalCapture(0);
	CHECK(m.report()==Report{});
}
#ifdef SS44_COMBO_MACRO_PREVIEW
void testTappingTerm(){
	Fixture f; auto& m=f.master; InputExtensionsConfig c,readback;
	c.tappingTerm=30; CHECK(m.applyInputExtensions(c,0,5,true,true));
	f.event(25,true,6); m.tick(35); CHECK(!m.report().mods); m.tick(36); CHECK(m.report().mods==1);
	CHECK(!m.applyInputExtensions(InputExtensionsConfig{},0,36,true,true));
	f.event(25,false,37); f.drain(); f.scan(40); f.scan(45);
	m.captureInputExtensions(readback); CHECK(readback.tappingTerm==30);
	CHECK(m.applyInputExtensions(InputExtensionsConfig{},0,45,true,true));
	f.event(25,true,46); m.tick(145); CHECK(!m.report().mods); m.tick(146); CHECK(m.report().mods==1);
	f.event(25,false,147); f.drain(); m.captureInputExtensions(readback); CHECK(!readback.tappingTerm);
}
void testTapOnPressConfiguration(){
	Fixture f; auto& m=f.master; InputExtensionsConfig c,out; c.tapOnPress=true; c.tappingTerm=30;
	CHECK(m.applyInputExtensions(c,0,5,true,true)); m.captureInputExtensions(out); CHECK(out.tapOnPress && out.tappingTerm==30);
	f.event(25,true,6); f.event(26,true,7); CHECK(f.has(6) && !m.report().mods); m.tick(36); CHECK(!m.report().mods);
	CHECK(!m.applyInputExtensions(InputExtensionsConfig{},0,36,true,true)); f.event(25,false,37); f.event(26,false,38); f.drain(); f.scan(40); f.scan(45);
	f.event(25,true,46); m.tick(76); f.event(26,true,77); CHECK(f.has(6) && m.report().mods==1); f.event(25,false,78); f.event(26,false,79); f.drain(); f.scan(80); f.scan(85);
	CHECK(m.applyInputExtensions(InputExtensionsConfig{},0,85,true,true)); m.captureInputExtensions(out); CHECK(!out.tapOnPress);
	f.event(25,true,86); f.event(26,true,87); CHECK(f.has(6) && m.report().mods==1); f.event(25,false,88); f.event(26,false,89);
}
void testDebounceConfiguration(){
	Fixture f; auto& m=f.master; f.map[0]=key(4); InputExtensionsConfig c,out; c.debounceMs=1;
	CHECK(m.applyInputExtensions(c,0,5,true,true) && m.inputDebounceMs()==1); m.captureInputExtensions(out); CHECK(out.debounceMs==1);
	bool raw=false; std::size_t row=0;
	auto scan=[&](std::uint32_t now){ m.scan(now,5,[&](std::size_t r){ row=r; },[&](std::size_t col){ return raw && !row && !col; },[](std::size_t){}); };
	raw=true; scan(6); scan(7); CHECK(f.has(4)); LocalPhysicalSample sample; CHECK(m.localPresenceSample(7,sample) && sample.raw==1 && !sample.stable);
	CHECK(!m.applyInputExtensions(InputExtensionsConfig{},0,7,true,true)); raw=false; scan(8); scan(9); CHECK(!f.has(4)); f.drain(); scan(13); CHECK(m.inputsReleased(13,true));
	c.debounceMs=101; CHECK(!m.applyInputExtensions(c,0,13,true,true) && m.inputDebounceMs()==1);
	CHECK(m.applyInputExtensions(InputExtensionsConfig{},0,13,true,true) && !m.inputDebounceMs());
	raw=true; scan(14); scan(15); CHECK(!f.has(4)); scan(19); CHECK(f.has(4));
}
void testConfigurationImage(){
	Fixture f; auto& m=f.master; InputExtensionsConfig c,readback; std::array<std::uint8_t,InputExtensionsImage::MaxBytes> image{},actual{};
	constexpr std::uint64_t reserved=(1ull<<20)|ConfigEntryKeys|ConfigApprovalKeys;
	c.comboCount=1; c.combos[0]={(1ull<<23)|(1ull<<26),1,key(4)};
	c.macroKey=27; c.stepCount=2; c.steps[0]={MacroOp::Press,5}; c.steps[1]={MacroOp::Release,5};
	c.triggerCount=1; c.triggers[0]={30,2,0,1000}; c.overrideCount=1; c.overrides[0]={4,2,0,2,8,0,1};
	CHECK(!m.applyInputExtensions(c,reserved,5,false,true) && !m.applyInputExtensions(c,reserved,5,true,false));
	CHECK(m.applyInputExtensions(c,reserved,5,true,true));
	// 旧Macroを新Comboに、旧One Shotを新Macroに、旧Comboを新One Shotに割り当て直す。
	c.combos[0].keys=(1ull<<27)|(1ull<<26); c.macroKey=30; c.triggers[0].key=23;
	const auto n=InputExtensionsImage::size(c); CHECK(InputExtensionsImage::encode(BoardId,KeyCount,Layers,reserved,c,image.data(),n));
	CHECK(InputExtensionsImage::decode(BoardId,KeyCount,Layers,reserved,image.data(),n,readback));
	CHECK(m.applyInputExtensions(readback,reserved,5,true,true));
	m.captureInputExtensions(readback); CHECK(InputExtensionsImage::encode(BoardId,KeyCount,Layers,reserved,readback,actual.data(),n) && image==actual);
	c.triggers[0].key=20; CHECK(!m.applyInputExtensions(c,reserved,5,true,true));
	c.triggers[0].key=18; CHECK(!m.applyInputExtensions(c,0,5,true,true));
	f.tap(23,6); CHECK(!m.applyInputExtensions(readback,reserved,8,true,true));
	f.event(22,true,8); CHECK(f.has(8)); f.event(22,false,9); f.drain();
	m.macroConnection(true); f.tap(30,10); m.tickMacro(12,true); CHECK(f.has(5)); f.drain(); m.tickMacro(13,true); CHECK(!f.has(5)); f.drain();
	f.event(27,true,14); f.event(26,true,15); CHECK(f.has(4)); f.event(27,false,16); f.event(26,false,17); f.drain();
	m.captureInputExtensions(readback); CHECK(InputExtensionsImage::encode(BoardId,KeyCount,Layers,reserved,readback,actual.data(),n) && image==actual);
	InputExtensionsConfig empty; f.scan(20); f.scan(25); CHECK(m.applyInputExtensions(empty,reserved,25,true,true));
	m.captureInputExtensions(readback); CHECK(InputExtensionsImage::size(readback)==24 && readback.macroKey==64);
}
void testMultipleMacros(){
	Fixture f; auto& m=f.master; InputExtensionsConfig c,out; c.macroCount=2; c.macros[0]={27,2}; c.macros[1]={30,2}; c.stepCount=4;
	c.steps[0]={MacroOp::Press,5}; c.steps[1]={MacroOp::Release,5}; c.steps[2]={MacroOp::Press,6}; c.steps[3]={MacroOp::Release,6};
	CHECK(m.applyInputExtensions(c,0,5,true,true)); m.captureInputExtensions(out); CHECK(out.macroCount==2 && out.macros[1].key==30 && out.macroKey==64);
	m.macroConnection(true); f.tap(27,6); m.tickMacro(8,true); CHECK(f.has(5)); f.drain(); f.tap(30,9); m.tickMacro(11,true); CHECK(m.report()==Report{}); f.drain();
	f.tap(30,12); m.tickMacro(14,true); CHECK(f.has(6)); f.drain(); m.macroConnection(false); CHECK(m.report()==Report{}); f.drain();
}
void testCombined(){
	Fixture f; auto& m=f.master;
	const OneShotTrigger t{30,2,0,1000}; const KeyOverrideRule rules[]={{4,2,0,2,8,0,1}};
	const ComboRule combo{(1ull<<23)|(1ull<<26),1,key(4)};
	const MacroStep macro[]={{MacroOp::Press,4},{MacroOp::Press,6},{MacroOp::Release,4},{MacroOp::Press,7},{MacroOp::Release,6},{MacroOp::Release,7}};
	CHECK(m.configureOneShot(&t,1,5,true,true) && m.configureOverride(rules,1,5,true,true));
	CHECK(m.configureCombo(&combo,1,30,5,true,true)); CHECK(!m.configureMacro(30,macro,6,5,true,true)); CHECK(m.configureMacro(27,macro,6,5,true,true));
	const OneShotTrigger overlap{23,1,0,1000}; CHECK(!m.configureOneShot(&overlap,1,5,true,true));
	m.macroConnection(true); f.tap(30,6); f.event(24,true,8); f.event(23,true,9); f.event(26,true,10); CHECK(f.has(8));
	f.event(26,false,11); f.event(23,false,12); f.drain();
	f.event(27,true,13); f.event(27,false,14); m.tickMacro(14,true); CHECK(f.has(8)); f.drain();
	m.tickMacro(15,true); CHECK(f.has(8) && f.has(6)); f.drain(); m.tickMacro(16,true); CHECK(!f.has(8) && f.has(6)); f.drain();
	m.tickMacro(17,true); CHECK(f.has(6) && f.has(7)); f.drain(); m.macroConnection(false); CHECK(!f.has(6) && !f.has(7) && m.report().mods==2); f.drain(); f.event(24,false,18);
	// Combo/Macro出力はOne Shotを消費しない。
	f.event(22,true,19); CHECK(f.has(8)); f.event(22,false,20); CHECK(m.report()==Report{});
#ifdef SS44_NKRO_PREVIEW
	CHECK(m.nkroSnapshot()==NkroReport{});
#endif
}
#endif
#ifdef SS44_COMPACT_HISTORY_TEST
void testCompactRuntime(){
	constexpr std::uint64_t reserved=(1ull<<20)|ConfigEntryKeys|ConfigApprovalKeys;
	HistoryCompactRuntime::Workspace saved{},before{},compare{}; HistoryCompactRuntime::Entry image{},baseline{}; InputExtensionsConfig scratch{};
	Keymap srcMap{}; DynamicKeymap srcDynamic(srcMap.data(),KeyCount,Layers); CHECK(srcDynamic.set(0,22,key(4)));
	CHECK(saveKeymap(srcDynamic,BoardId,saved.keys.data(),saved.keys.size()));
	DanceEntry dance{}; dance.key=28; dance.binding.count=1; dance.binding.taps[0]=key(9);
	CHECK(saveDanceImage(srcDynamic,BoardId,&dance,1,saved.dance.data(),48));
	saved.config.comboCount=1; saved.config.combos[0]={(1ull<<23)|(1ull<<26),1,key(5)};
	saved.config.stepCount=2; saved.config.macroKey=27; saved.config.steps[0]={MacroOp::Press,6}; saved.config.steps[1]={MacroOp::Release,6};
	saved.config.triggerCount=1; saved.config.triggers[0]={30,2,0,1000}; saved.config.overrideCount=1; saved.config.overrides[0]={4,2,0,2,8,0,1};
	const auto n=InputExtensionsImage::size(saved.config); CHECK(InputExtensionsImage::encode(BoardId,KeyCount,Layers,reserved,saved.config,saved.extensions.data(),n));
	image.keymap=saved.keys.data(); image.dance=saved.dance.data(); image.danceSize=48; image.extensions=saved.extensions.data(); image.extensionsSize=n;
	Keymap bootMap=defaultKeymap(); DynamicKeymap bootDynamic(bootMap.data(),KeyCount,Layers); Master boot(bootMap,100,10,60,nullptr,50,&previewInputExtensions(),&previewInterpretExtensions()); HistoryCompactRuntime bootRuntime(boot,bootDynamic);
	CHECK(bootRuntime.capture(before,reserved,baseline)); CHECK(!bootRuntime.matches(baseline,before,reserved));
	CHECK(!bootRuntime.restoreAtBoot(image,reserved|(1ull<<30),scratch) && bootRuntime.matches(baseline,compare,reserved));
	saved.extensions[20]^=1; CHECK(!bootRuntime.restoreAtBoot(image,reserved,scratch) && bootRuntime.matches(baseline,compare,reserved)); saved.extensions[20]^=1;
	saved.dance[12]^=1; CHECK(!bootRuntime.restoreAtBoot(image,reserved,scratch) && bootRuntime.matches(baseline,compare,reserved)); saved.dance[12]^=1;
	CHECK(bootRuntime.restoreAtBoot(image,reserved,scratch) && bootRuntime.matches(image,compare,reserved)); CHECK(!bootRuntime.restoreAtBoot(image,reserved,scratch));
	boot.remote({30,true,6}); boot.remote({30,false,7}); boot.remote({22,true,8}); CHECK(boot.report().keys[0]==8 && !boot.report().mods); boot.remote({22,false,9});
	// 旧形式の拡張なしを復元すると、評価割当はすべて解除される。
	Keymap oldMap=defaultKeymap(); DynamicKeymap oldDynamic(oldMap.data(),KeyCount,Layers); Master old(oldMap,100,10,60,nullptr,50,&previewInputExtensions(),&previewInterpretExtensions()); HistoryCompactRuntime oldRuntime(old,oldDynamic);
	auto legacy=image; legacy.extensions=nullptr; legacy.extensionsSize=0;
	CHECK(oldRuntime.restoreAtBoot(legacy,reserved,scratch) && oldRuntime.matches(legacy,compare,reserved)); CHECK(oldRuntime.capture(before,reserved,baseline) && !baseline.extensionsSize);
	old.remote({22,true,6}); CHECK(old.report().keys[0]==4); old.remote({22,false,7}); while(old.reports().front()){ old.reports().pop(); }
	old.scan(10,5,[](std::size_t){},[](std::size_t){return false;},[](std::size_t){}); old.scan(15,5,[](std::size_t){},[](std::size_t){return false;},[](std::size_t){});
	CHECK(!oldRuntime.apply(image,reserved,scratch,15,false,true) && !oldRuntime.apply(image,reserved,scratch,15,true,false) && oldRuntime.matches(legacy,compare,reserved));
	saved.keys[12]^=1; CHECK(!oldRuntime.apply(image,reserved,scratch,15,true,true)); saved.keys[12]^=1; CHECK(oldRuntime.matches(legacy,compare,reserved));
	old.remote({22,true,15}); CHECK(!oldRuntime.apply(image,reserved,scratch,15,true,true)); old.remote({22,false,16}); while(old.reports().front()){ old.reports().pop(); }
	old.scan(20,5,[](std::size_t){},[](std::size_t){return false;},[](std::size_t){}); old.scan(25,5,[](std::size_t){},[](std::size_t){return false;},[](std::size_t){});
	CHECK(oldRuntime.apply(image,reserved,scratch,25,true,true) && oldRuntime.matches(image,compare,reserved));
	old.remote({30,true,26}); old.remote({30,false,27}); old.remote({22,true,28}); CHECK(old.report().keys[0]==8); old.remote({22,false,29});
}
#endif
void testPreviewDefaults(){
	const auto map=defaultKeymap();
	Master m(map,100,10,60,nullptr,50
#ifdef SS44_COMBO_MACRO_PREVIEW
		,&previewInputExtensions()
#endif
		,&previewInterpretExtensions());
	// 実際の既定配列で右ID30のOne Shot ShiftとID29のH→F15を確認する。
	m.remote({30,true,6,false}); m.remote({30,false,7,false});
	CHECK(m.report()==Report{});
	m.remote({29,true,8,false});
	CHECK(m.report().keys[0]==106 && !m.report().mods);
	m.remote({29,false,9,false}); CHECK(m.report()==Report{});
	m.remote({29,true,10,false}); CHECK(m.report().keys[0]==11 && !m.report().mods);
	m.remote({29,false,11,false}); CHECK(m.report()==Report{});
}
int main(){ testOneShotAndOverride(); testOneShotConsumption(); testOneShotPhysicalEvidence(); testPreviewDefaults();
#ifdef SS44_COMBO_MACRO_PREVIEW
	testCombined(); testTappingTerm(); testTapOnPressConfiguration(); testDebounceConfiguration(); testConfigurationImage(); testMultipleMacros();
#endif
#ifdef SS44_COMPACT_HISTORY_TEST
	testCompactRuntime();
#endif
	std::cout<<"SS44 One Shot/Override PASS\n";
}
