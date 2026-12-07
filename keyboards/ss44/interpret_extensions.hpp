#pragma once
#include "board.hpp"
#include <one_shot.hpp>
#include <key_override.hpp>
namespace ss44 {
using OneShotTrigger=keycore::OneShotTrigger;
// 物理入力の予約と解釈済み論理出力の置換を別段階で扱う。承認処理へ出力を戻さない。
class InterpretExtensions {
	keycore::OneShot shot_;
	std::array<OneShotTrigger,8> triggers_{};
	std::size_t triggerCount_=0;
	std::uint64_t mask_=0,down_=0;
	std::uint32_t now_=0;
	keycore::KeyOverride<KeyCount+1+8> overrides_;
	std::array<keycore::KeyOverrideRule,32> rules_{};
	std::size_t ruleCount_=0;
	std::array<std::uint8_t,KeyCount> layers_{};
public:
	std::size_t triggerCount() const{ return triggerCount_; }
	std::size_t ruleCount() const{ return ruleCount_; }
	const OneShotTrigger* triggers() const{ return triggers_.data(); }
	const keycore::KeyOverrideRule* rules() const{ return rules_.data(); }
	bool idle() const{ return !shot_.pending() && !down_ && overrides_.idle(); }
	std::uint64_t triggerMask() const{ return mask_; }
	bool trigger(std::size_t key) const{ return key<KeyCount && (mask_&(std::uint64_t{1}<<key)); }
	bool triggerDown(std::size_t key) const{ return key<KeyCount && (down_&(std::uint64_t{1}<<key)); }
	void advance(std::uint32_t now){ now_=now; shot_.tick(now); }
	void cancelPending(){ shot_.cancel(); }
	// 起動済み入力の最中に割当を変更しない。物理承認と入力停止の確認は呼出し側で行う。
	bool configureOneShot(const OneShotTrigger* entries,std::size_t count,std::uint64_t used){
		if(!idle() || count>triggers_.size() || (count && !entries)){ return false; }
		std::uint64_t mask=0;
		for(std::size_t i=0;i<count;++i){ const auto& t=entries[i]; if(t.key>=KeyCount || (!t.mods && !t.layer) || t.layer>=Layers || !t.timeout || t.timeout>60000){ return false; } const auto bit=std::uint64_t{1}<<t.key; if((used|mask)&bit){ return false; } mask|=bit; }
		for(std::size_t i=0;i<count;++i){ triggers_[i]=entries[i]; } triggerCount_=count; mask_=mask; return true;
	}
	bool configureOverride(const keycore::KeyOverrideRule* rules,std::size_t count){
		if(!idle() || count>rules_.size() || (count && !rules)){ return false; }
		for(std::size_t i=0;i<count;++i){ if(!keycore::validKeyOverride(rules[i]) || (rules[i].layers>>Layers)){ return false; } }
		for(std::size_t i=0;i<count;++i){ rules_[i]=rules[i]; } ruleCount_=count; return true;
	}
	void triggerEvent(keycore::Event e){
		if(!trigger(e.key)){ return; } const auto bit=std::uint64_t{1}<<e.key;
		if(e.cancel || !e.down){ down_&=~bit; if(e.cancel){ shot_.cancel(); } return; }
		if(down_&bit){ return; } down_|=bit;
		for(std::size_t i=0;i<triggerCount_;++i){ const auto& t=triggers_[i]; if(t.key==e.key){ shot_.arm(t.mods,t.layer,e.ms,t.timeout); break; } }
	}
	void resolved(std::size_t slot,unsigned layer){ if(slot<KeyCount){ layers_[slot]=static_cast<std::uint8_t>(layer); } }
	// 通常の非DualキーだけにOne Shotを消費する。Danceへの一時割当変更はこの評価段階では行わない。
	template<class HasDance> keycore::Action resolve(keycore::LayerMap& layers,std::size_t slot,HasDance hasDance){
		const auto base=layers.resolve(slot); resolved(slot,layers.activeLayer());
		if(!shot_.pending()){ return base; }
		const auto binding=shot_.peek(); layers.hold(binding.layer,true); const auto candidate=layers.resolve(slot); const auto layer=layers.activeLayer(); const bool dance=hasDance(slot); layers.hold(binding.layer,false);
		if(dance || !candidate.usage || candidate.dual || candidate.layer || candidate.transparent){ return base; }
		resolved(slot,layer); return shot_.take(now_,true).decorate(candidate);
	}
	// Tap/Hold/Dance、Combo、Macroの各出力元は異なるスロットを使う。
	template<class Emit> void emit(std::size_t slot,keycore::Action a,bool down,unsigned layer,Emit sink){
		if(!down){ overrides_.release(slot,sink); return; }
		if(slot<KeyCount){ layer=layers_[slot]; }
		// Dualの解釈は既に終了している。論理出力では解釈用フラグを使用しない。
		a.dual=false; a.transparent=false; overrides_.press(slot,a,overrides_.inputMods(),layer,rules_.data(),ruleCount_,sink);
	}
	std::uint8_t reportMods(std::uint8_t raw) const{ return overrides_.effectiveMods(raw); }
};
}
