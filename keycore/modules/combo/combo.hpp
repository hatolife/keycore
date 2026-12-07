#pragma once
#include <keycore/event.hpp>
#include <array>
namespace keycore {
struct ComboRule { std::uint64_t keys=0; std::uint32_t layers=0; Action action{}; };
// 最大64物理キーの入力前段。確定出力は論理アクションであり、物理承認を生成しない。
class Combo {
	std::array<ComboRule,16> rules_{};
	std::array<std::size_t,4> order_{};
	std::size_t count_=0,ordered_=0;
	std::uint64_t down_=0,forwarded_=0,pending_=0,suppressed_=0;
	ComboRule candidate_{};
	std::uint32_t since_=0,term_=30;
	unsigned layer_=0;
	bool emitted_=false;
	static unsigned bits(std::uint64_t mask){ unsigned n=0; while(mask){ mask&=mask-1; ++n; } return n; }
	static bool valid(const ComboRule& r){ return bits(r.keys)>=2 && bits(r.keys)<=4 && r.layers && r.action.usage>=4 && r.action.usage<0xe0 && !r.action.layer && !r.action.dual && !r.action.transparent; }
	void clearPending(){ pending_=0; ordered_=0; candidate_={}; }
	template<class Forward> void flush(std::uint32_t now,Forward forward){
		// 下流に古い時刻を再投入せず、確定した時点を押下時刻とする。
		for(std::size_t i=0;i<ordered_;++i){ const auto k=order_[i]; forwarded_|=std::uint64_t{1}<<k; forward(Event{k,true,now}); }
		clearPending();
	}
public:
	std::size_t ruleCount() const{ return count_; }
	std::uint32_t term() const{ return term_; }
	const ComboRule* rules() const{ return rules_.data(); }
	bool pressed(std::size_t key) const{ return key<64 && (down_&(std::uint64_t{1}<<key)); }
	bool idle() const{ return !down_ && !pending_ && !suppressed_ && !emitted_; }
	// 同一レイヤーの重複する組合せを拒否し、優先順位の曖昧さを避ける。
	static bool validate(const ComboRule* rules,std::size_t count,std::uint32_t term){
		if(count>16 || (count && !rules) || !term || term>100){ return false; }
		for(std::size_t i=0;i<count;++i){ if(!valid(rules[i])){ return false; } for(std::size_t j=0;j<i;++j){ if((rules[i].layers&rules[j].layers) && (rules[i].keys&rules[j].keys)){ return false; } } }
		return true;
	}
	bool configure(const ComboRule* rules,std::size_t count,std::uint32_t term){
		if(!idle() || !validate(rules,count,term)){ return false; }
		for(std::size_t i=0;i<count;++i){ rules_[i]=rules[i]; } count_=count; term_=term; return true;
	}
	template<class Forward> void tick(std::uint32_t now,unsigned layer,Forward forward){ if(pending_ && (layer!=layer_ || now-since_>=term_)){ flush(now,forward); } }
	template<class Forward,class Emit> void event(Event e,unsigned layer,Forward forward,Emit emit){
		if(e.key>=64){ return; }
		const auto bit=std::uint64_t{1}<<e.key;
		// 取消は期限切れ判定に先行し、未確定キーを短押しとして出力しない。
		if(e.cancel){
			down_&=~bit;
			if(pending_&bit){ suppressed_|=pending_&~bit; clearPending(); }
			if(suppressed_&bit){ suppressed_&=~bit; if(emitted_){ emit(candidate_.action,false); emitted_=false; candidate_={}; } }
			if(forwarded_&bit){ forwarded_&=~bit; forward(Event{e.key,false,e.ms,true}); }
			return;
		}
		tick(e.ms,layer,forward);
		if(e.down==bool(down_&bit)){ return; }
		if(!e.down){
			down_&=~bit;
			if(pending_&bit){ flush(e.ms,forward); }
			if(suppressed_&bit){ suppressed_&=~bit; if(emitted_){ emit(candidate_.action,false); emitted_=false; candidate_={}; } return; }
			if(forwarded_&bit){ forwarded_&=~bit; forward(e); }
			return;
		}
		down_|=bit;
		if(pending_ && !(candidate_.keys&bit)){ flush(e.ms,forward); }
		if(!pending_ && !suppressed_ && layer<32){
			for(std::size_t i=0;i<count_;++i){ const auto& r=rules_[i]; if((r.layers&(std::uint32_t{1}<<layer)) && (r.keys&bit) && !(r.keys&(down_&~bit))){ candidate_=r; layer_=layer; since_=e.ms; pending_=bit; order_[ordered_++]=e.key; return; } }
		}else if(pending_){
			pending_|=bit; order_[ordered_++]=e.key;
			if(pending_==candidate_.keys){ suppressed_=pending_; pending_=0; ordered_=0; emitted_=true; emit(candidate_.action,true); }
			return;
		}
		forwarded_|=bit; forward(e);
	}
	// 設定変更・全通信断時に未確定押下を破棄し、確定出力を解放する。
	template<class Forward,class Emit> void cancelAll(std::uint32_t now,Forward forward,Emit emit){
		if(emitted_){ emit(candidate_.action,false); }
		for(std::size_t k=0;k<64;++k){ if(forwarded_&(std::uint64_t{1}<<k)){ forward(Event{k,false,now,true}); } }
		down_=forwarded_=suppressed_=0; emitted_=false; clearPending();
	}
};
}
