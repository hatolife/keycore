#pragma once
#include <keycore/event.hpp>
#include <array>
namespace keycore {
struct KeyOverrideRule {
	std::uint8_t trigger=0,required=0,forbidden=0,suppress=0,replacement=0,replacementMods=0;
	std::uint32_t layers=0;
};
inline bool validKeyOverride(const KeyOverrideRule& r){
	return r.trigger>=4 && r.trigger<0xe0 && r.replacement>=4 && r.replacement<0xe0 && r.required && !(r.required&r.forbidden) && !(r.suppress&~r.required) && r.layers;
}
// 論理出力の押下単位で置換を固定し、解放時には同じ出力を解放する。
// 呼出し側は安定した出力スロットを割り当て、レポートの修飾だけにeffectiveModsを適用する。
template<std::size_t Slots> class KeyOverride {
	struct Slot { Action action{}; std::uint8_t suppress=0,force=0,sourceMods=0; bool active=false; };
	std::array<Slot,Slots> slots_{};
public:
	template<class Emit> bool press(std::size_t slot,Action a,std::uint8_t mods,unsigned layer,const KeyOverrideRule* rules,std::size_t count,Emit emit){
		if(slot>=Slots || slots_[slot].active || a.dual || a.transparent || layer>=32 || count>32 || (count && !rules)){ return false; }
		for(std::size_t i=0;i<count;++i){ if(!validKeyOverride(rules[i])){ return false; } }
		Slot s; s.action=a; s.active=true; s.sourceMods=a.mods; mods|=a.mods;
		if(!a.layer && a.usage){
			for(std::size_t i=0;i<count;++i){ const auto& r=rules[i];
				if(r.trigger!=a.usage || !(r.layers&(std::uint32_t{1}<<layer)) || (mods&r.required)!=r.required || (mods&r.forbidden)){ continue; }
				s.action.usage=r.replacement; s.action.mods|=r.replacementMods; s.suppress=r.suppress; s.force=r.replacementMods; break;
			}
		}
		slots_[slot]=s; emit(s.action,true); return true;
	}
	template<class Emit> bool release(std::size_t slot,Emit emit){
		if(slot>=Slots || !slots_[slot].active){ return false; }
		const auto a=slots_[slot].action; slots_[slot]={}; emit(a,false); return true;
	}
	template<class Emit> void cancelRange(std::size_t first,std::size_t count,Emit emit){
		if(first>=Slots){ return; } if(count>Slots-first){ count=Slots-first; }
		for(std::size_t i=0;i<count;++i){ release(first+i,emit); }
	}
	// 置換後の修飾を別のルールの条件へ逆流させない。
	std::uint8_t inputMods() const{ std::uint8_t mods=0; for(const auto& s:slots_){ if(s.active){ mods|=s.sourceMods; } } return mods; }
	std::uint8_t effectiveMods(std::uint8_t raw) const{
		std::uint8_t suppress=0,force=0;
		for(const auto& s:slots_){ if(s.active){ suppress|=s.suppress; force|=s.force; } }
		return static_cast<std::uint8_t>((raw&~suppress)|force);
	}
	bool idle() const{ for(const auto& s:slots_){ if(s.active){ return false; } } return true; }
};
}
