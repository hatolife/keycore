#pragma once
#include <combo.hpp>
#include <macro.hpp>
#include <key_override.hpp>
#include <one_shot.hpp>
#include <keymap_image.hpp>
namespace keycore {
// 現行モジュールの上限に合わせた設定候補。NKROのUSB記述子はビルド時に選択する。
struct InputExtensionsConfig {
	std::array<ComboRule,16> combos{};
	std::array<MacroStep,64> steps{};
	std::array<MacroBinding,8> macros{};
	std::array<OneShotTrigger,8> triggers{};
	std::array<KeyOverrideRule,32> overrides{};
	std::size_t comboCount=0,stepCount=0,triggerCount=0,overrideCount=0;
	std::uint32_t comboTerm=30;
	std::uint32_t tappingTerm=0,debounceMs=0;
	bool tapOnPress=false;
	std::size_t macroKey=64,macroCount=0;
};
// ボードの物理承認用キーを占有する設定と、入力前段の割当競合を拒否する。
inline bool validateInputExtensions(const InputExtensionsConfig& c,std::size_t keys,unsigned layers,std::uint64_t reserved){
	if(c.tappingTerm>10000 || c.debounceMs>100 || !keys || keys>64 || !layers || layers>32 || c.comboCount>c.combos.size() || c.stepCount>c.steps.size() || c.triggerCount>c.triggers.size() || c.overrideCount>c.overrides.size() || !Combo::validate(c.combos.data(),c.comboCount,c.comboTerm)){ return false; }
	const auto keyMask=~std::uint64_t{0}>>(64-keys);
	const auto layerMask=~std::uint32_t{0}>>(32-layers);
	std::uint64_t used=reserved;
	for(std::size_t i=0;i<c.comboCount;++i){ const auto& r=c.combos[i]; if((r.keys&~keyMask) || (r.keys&reserved) || (r.layers&~layerMask)){ return false; } used|=r.keys; }
	if(c.macroCount){
		if(c.macroKey!=64 || !validateMacroBindings(c.macros.data(),c.macroCount,c.steps.data(),c.stepCount,keys,used)){ return false; }
	}else if(c.stepCount){
		if(c.macroKey>=keys || (used&(std::uint64_t{1}<<c.macroKey)) || !MacroPlayer::validate(c.steps.data(),c.stepCount)){ return false; }
		used|=std::uint64_t{1}<<c.macroKey;
	}else if(c.macroKey!=64){ return false; }
	for(std::size_t i=0;i<c.triggerCount;++i){ const auto& t=c.triggers[i]; if(t.key>=keys || (!t.mods && !t.layer) || t.layer>=layers || !t.timeout || t.timeout>60000 || (used&(std::uint64_t{1}<<t.key))){ return false; } used|=std::uint64_t{1}<<t.key; }
	for(std::size_t i=0;i<c.overrideCount;++i){ const auto& r=c.overrides[i]; if(!validKeyOverride(r) || (r.layers&~layerMask)){ return false; } }
	return true;
}
// KCIX v1〜v5は明示的なLE形式とCRCを使用する。v5は通常Tap/HoldのTap優先方針を持つ。
class InputExtensionsImage {
	static constexpr std::size_t Header=20;
	static std::size_t length(std::size_t combos,std::size_t steps,std::size_t triggers,std::size_t rules){ return Header+16*combos+6*steps+8*triggers+12*rules+4; }
	static bool zero(const std::uint8_t* p,std::size_t n){ for(std::size_t i=0;i<n;++i){ if(p[i]){ return false; } } return true; }
public:
	static constexpr std::size_t MaxBytes=1112;
	static std::size_t size(const InputExtensionsConfig& c){ if(c.comboCount>16 || c.stepCount>64 || c.triggerCount>8 || c.overrideCount>32){ return 0; } return length(c.comboCount,c.stepCount,c.triggerCount,c.overrideCount); }
	// 失敗時は出力画像を変更しない。CRCは破損検出用であり認証ではない。
	static bool encode(std::uint32_t board,std::size_t keys,unsigned layers,std::uint64_t reserved,const InputExtensionsConfig& c,std::uint8_t* out,std::size_t bytes){
		if(!board || !out || bytes!=size(c) || !validateInputExtensions(c,keys,layers,reserved)){ return false; }
		out[0]='K'; out[1]='C'; out[2]='I'; out[3]='X'; out[4]=1; if(c.macroCount){ out[4]=2; } if(c.tappingTerm){ out[4]=3; } if(c.debounceMs){ out[4]=4; } if(c.tapOnPress){ out[4]=5; } out[5]=static_cast<std::uint8_t>(keys); out[6]=static_cast<std::uint8_t>(layers); out[7]=static_cast<std::uint8_t>(c.debounceMs|(c.tapOnPress?128u:0u));
		imageWrite32(out+8,board); out[12]=static_cast<std::uint8_t>(c.comboCount); out[13]=static_cast<std::uint8_t>(c.stepCount); out[14]=static_cast<std::uint8_t>(c.triggerCount); out[15]=static_cast<std::uint8_t>(c.overrideCount);
		out[16]=static_cast<std::uint8_t>(c.comboTerm); out[17]=static_cast<std::uint8_t>(c.macroKey); write16(out+18,static_cast<std::uint16_t>(c.tappingTerm));
		auto* p=out+Header;
		for(std::size_t i=0;i<c.comboCount;++i,p+=16){ const auto& r=c.combos[i]; imageWrite32(p,static_cast<std::uint32_t>(r.keys)); imageWrite32(p+4,static_cast<std::uint32_t>(r.keys>>32)); imageWrite32(p+8,r.layers); p[12]=r.action.usage; p[13]=r.action.mods; p[14]=p[15]=0; }
		std::size_t next=0,slot=0;
		for(std::size_t i=0;i<c.stepCount;++i,p+=6){ const auto& s=c.steps[i]; p[0]=static_cast<std::uint8_t>(s.op); p[1]=s.usage; p[2]=s.mods; p[3]=0; if(slot<c.macroCount && i==next){ p[3]=c.macros[slot].key+1; next+=c.macros[slot++].count; } write16(p+4,s.ms); }
		for(std::size_t i=0;i<c.triggerCount;++i,p+=8){ const auto& t=c.triggers[i]; p[0]=static_cast<std::uint8_t>(t.key); p[1]=t.mods; p[2]=t.layer; p[3]=0; imageWrite32(p+4,t.timeout); }
		for(std::size_t i=0;i<c.overrideCount;++i,p+=12){ const auto& r=c.overrides[i]; p[0]=r.trigger; p[1]=r.required; p[2]=r.forbidden; p[3]=r.suppress; p[4]=r.replacement; p[5]=r.replacementMods; p[6]=p[7]=0; imageWrite32(p+8,r.layers); }
		imageWrite32(p,keymapCrc(out,bytes-4)); return true;
	}
	// 呼出し側の候補作業領域へ復号する。失敗時は件数を無効化し、実行中の設定には触れない。
	static bool decode(std::uint32_t board,std::size_t keys,unsigned layers,std::uint64_t reserved,const std::uint8_t* in,std::size_t bytes,InputExtensionsConfig& c){
		c.comboCount=c.stepCount=c.triggerCount=c.overrideCount=c.macroCount=0; c.comboTerm=30; c.macroKey=64; c.tappingTerm=c.debounceMs=0; c.tapOnPress=false;
		if(!board || !in || bytes<Header+4 || bytes>MaxBytes || !keys || keys>64 || !layers || layers>32 || in[0]!='K' || in[1]!='C' || in[2]!='I' || in[3]!='X' || (in[4]<1 || in[4]>5) || in[5]!=keys || in[6]!=layers || imageRead32(in+8)!=board){ return false; }
		const auto term=read16(in+18); const auto debounce=static_cast<std::uint8_t>(in[7]&127u); const bool tap=(in[7]&128u)!=0;
		if((in[4]<3 && term) || (in[4]==3 && !term) || term>10000 || (in[4]<4 && debounce) || (in[4]==4 && !debounce) || debounce>100 || tap!=(in[4]==5)){ return false; }
		const std::size_t nc=in[12],ns=in[13],nt=in[14],nr=in[15];
		if(nc>16 || ns>64 || nt>8 || nr>32 || bytes!=length(nc,ns,nt,nr) || imageRead32(in+bytes-4)!=keymapCrc(in,bytes-4)){ return false; }
		const auto* p=in+Header;
		for(std::size_t i=0;i<nc;++i,p+=16){ if(!zero(p+14,2)){ return false; } c.combos[i]={std::uint64_t(imageRead32(p))|(std::uint64_t(imageRead32(p+4))<<32),imageRead32(p+8),key(p[12],p[13])}; }
		std::size_t slots=0;
		if(in[4]==2 && (!ns || in[17]!=64)){ return false; }
		const bool multi=in[4]==2 || (in[4]>=3 && ns && in[17]==64);
		for(std::size_t i=0;i<ns;++i,p+=6){
			if(!multi){ if(p[3]){ return false; } }else{
				if(p[3]){ if(slots==c.macros.size() || p[3]>keys){ return false; } c.macros[slots++]={static_cast<std::uint8_t>(p[3]-1),0}; }
				if(!slots){ return false; } ++c.macros[slots-1].count;
			}
			c.steps[i]={static_cast<MacroOp>(p[0]),p[1],p[2],read16(p+4)};
		}
		for(std::size_t i=0;i<nt;++i,p+=8){ if(p[3]){ return false; } c.triggers[i]={p[0],p[1],p[2],imageRead32(p+4)}; }
		for(std::size_t i=0;i<nr;++i,p+=12){ if(!zero(p+6,2)){ return false; } c.overrides[i]={p[0],p[1],p[2],p[3],p[4],p[5],imageRead32(p+8)}; }
		c.macroCount=slots; c.comboCount=nc; c.stepCount=ns; c.triggerCount=nt; c.overrideCount=nr; c.comboTerm=in[16]; c.macroKey=in[17]; c.tappingTerm=term; c.debounceMs=debounce; c.tapOnPress=tap;
		if(validateInputExtensions(c,keys,layers,reserved)){ return true; }
		c.comboCount=c.stepCount=c.triggerCount=c.overrideCount=c.macroCount=0; c.comboTerm=30; c.macroKey=64; c.tappingTerm=c.debounceMs=0; c.tapOnPress=false; return false;
	}
};
}
