#pragma once
#include <keycore/event.hpp>
#include <array>
namespace keycore {
enum class MacroOp : std::uint8_t { Press, Release, Wait };
struct MacroStep { MacroOp op; std::uint8_t usage=0,mods=0; std::uint16_t ms=0; };
// 通常キー・修飾キーの論理出力だけを扱い、物理承認やレイヤーを生成しない。
class MacroPlayer {
	static constexpr std::size_t MaxSteps=64,MaxHeld=8;
	std::array<MacroStep,MaxSteps> steps_{};
	std::array<Action,MaxHeld> held_{};
	std::array<std::uint8_t,MaxHeld> heldSlots_{};
	std::uint8_t usedSlots_=0;
	std::size_t count_=0,index_=0,heldCount_=0;
	std::uint32_t started_=0,since_=0,wait_=0;
	static bool same(Action a,Action b){ return a.usage==b.usage && a.mods==b.mods; }
	static std::size_t find(const std::array<Action,MaxHeld>& held,std::size_t n,Action a){ for(std::size_t i=0;i<n;++i){ if(same(held[i],a)){ return i; } } return n; }
	static bool valid(const MacroStep* steps,std::size_t count){
		if(!steps || !count || count>MaxSteps){ return false; }
		std::array<Action,MaxHeld> held{}; std::size_t n=0; std::uint32_t total=0;
		for(std::size_t i=0;i<count;++i){ const auto& s=steps[i];
			if(s.op==MacroOp::Wait){ if(s.usage || s.mods || !s.ms || s.ms>5000 || total+s.ms>20000){ return false; } total+=s.ms; continue; }
			if(s.ms || (s.usage && (s.usage<4 || s.usage>=0xe0)) || (!s.usage && !s.mods)){ return false; }
			const auto a=key(s.usage,s.mods); const auto at=find(held,n,a);
			if(s.op==MacroOp::Press){ if(at!=n || n==MaxHeld){ return false; } held[n++]=a; }
			else if(s.op==MacroOp::Release){ if(at==n){ return false; } held[at]=held[--n]; }
			else{ return false; }
		}
		return n==0;
	}
public:
	bool active() const{ return count_!=0; }
	static bool validate(const MacroStep* steps,std::size_t count){ return valid(steps,count); }
	// 全命令を検証してから固定長領域へコピーする。実行中の差替えは拒否する。
	bool start(const MacroStep* steps,std::size_t count,std::uint32_t now){
		if(active() || !valid(steps,count)){ return false; }
		for(std::size_t i=0;i<count;++i){ steps_[i]=steps[i]; }
		count_=count; index_=heldCount_=wait_=usedSlots_=0; started_=since_=now; return true;
	}
	// 通信断や設定変更時はこのマクロ自身の押下分だけを解放する。
	template<class Emit> void cancel(Emit emit){
		while(heldCount_){ --heldCount_; emitLogicalSlot(emit,heldSlots_[heldCount_],held_[heldCount_],false); }
		usedSlots_=0;
		count_=index_=wait_=0;
	}
	// 一回のtickで最大一論理出力。送信側が受け付けられない場合は進めない。
	template<class Emit> void tick(std::uint32_t now,bool ready,Emit emit){
		if(!active()){ return; }
		if(now-started_>=30000u){ cancel(emit); return; }
		if(wait_ && now-since_<wait_){ return; }
		wait_=0;
		if(index_==count_){ count_=index_=0; return; }
		if(!ready){ return; }
		const auto s=steps_[index_++];
		if(s.op==MacroOp::Wait){ since_=now; wait_=s.ms; return; }
		const auto a=key(s.usage,s.mods);
		if(s.op==MacroOp::Press){
			// 論理出力スロットは他の押下の解放で移動させない。
			std::uint8_t slot=0; while(usedSlots_&(1u<<slot)){ ++slot; }
			usedSlots_|=static_cast<std::uint8_t>(1u<<slot); held_[heldCount_]=a; heldSlots_[heldCount_++]=slot; emitLogicalSlot(emit,slot,a,true);
		}else{
			const auto at=find(held_,heldCount_,a),slot=std::size_t(heldSlots_[at]); --heldCount_; held_[at]=held_[heldCount_]; heldSlots_[at]=heldSlots_[heldCount_];
			usedSlots_&=static_cast<std::uint8_t>(~(1u<<slot)); emitLogicalSlot(emit,slot,a,false);
		}
		if(index_==count_){ count_=index_=0; }
	}
};
struct MacroBinding { std::uint8_t key=0,count=0; };
// 物理トリガーごとに独立した命令列を検証する。合計64命令、最大8スロットとする。
inline bool validateMacroBindings(const MacroBinding* bindings,std::size_t count,const MacroStep* steps,std::size_t stepCount,std::size_t keys,std::uint64_t& used){
	if(!keys || keys>64 || count>8 || stepCount>64 || (count && (!bindings || !steps))){ return false; }
	std::size_t offset=0; auto mask=used;
	for(std::size_t i=0;i<count;++i){ const auto& b=bindings[i]; if(b.key>=keys || (mask&(std::uint64_t{1}<<b.key)) || b.count>stepCount-offset || !MacroPlayer::validate(steps+offset,b.count)){ return false; } mask|=std::uint64_t{1}<<b.key; offset+=b.count; }
	if(offset!=stepCount){ return false; } used=mask; return true;
}
}
