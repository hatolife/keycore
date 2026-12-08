#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace keycore {
template<std::size_t Capacity> class OathBindingImage;
// 通常キーマップの4Bアクションとは分離した個体専用割当。共有用キーマップには含めない。
template<std::size_t Capacity> class OathKeyBindings {
	static_assert(Capacity>0,"empty OATH binding table");
	friend class OathBindingImage<Capacity>;
	struct Entry { std::uint8_t layer=0,key=0; std::uint64_t id=0; };
	std::array<Entry,Capacity> entries_{};
	std::uint64_t generation_=1;
public:
	OathKeyBindings()=default;
	OathKeyBindings(const OathKeyBindings&)=delete;
	OathKeyBindings& operator=(const OathKeyBindings&)=delete;
	std::uint64_t generation() const{ return generation_; }
	std::uint64_t lookup(unsigned layer,unsigned key) const{
		if(layer>=32 || key>=64){ return 0; }
		for(const auto& e:entries_){ if(e.id && e.layer==layer && e.key==key){ return e.id; } } return 0;
	}
	// 解除失効時に全割当を消去する。世代上限では再登録も拒否する。
	void clear(){
		bool changed=false; for(const auto& e:entries_){ if(e.id){ changed=true; break; } }
		entries_={}; if(changed && generation_!=UINT64_MAX){ ++generation_; }
	}
	// id=0は割当解除。対象IDの存在確認・認可・保存は呼出し元が担当する。
	bool set(unsigned layer,unsigned key,std::uint64_t id){
		if(layer>=32 || key>=64){ return false; }
		Entry* empty=nullptr;
		for(auto& e:entries_){
			if(!e.id){ if(!empty){ empty=&e; } continue; }
			if(e.layer!=layer || e.key!=key){ continue; }
			if(e.id==id){ return true; }
			if(generation_==UINT64_MAX){ return false; }
			e.id=id; ++generation_; return true;
		}
		if(!id){ return true; }
		if(!empty || generation_==UINT64_MAX){ return false; }
		*empty={static_cast<std::uint8_t>(layer),static_cast<std::uint8_t>(key),id}; ++generation_; return true;
	}
};
struct OathPhysicalContext {
	std::uint64_t connection=0,lease=0,binding=0;
	unsigned layer=0;
	std::uint64_t fido=0; std::uint32_t generation=0;
	bool operator==(const OathPhysicalContext& b) const{ return connection==b.connection && lease==b.lease && binding==b.binding && layer==b.layer && fido==b.fido && generation==b.generation; }
};
struct OathPhysicalSelection { std::uint64_t id=0; unsigned key=0; OathPhysicalContext context{}; };
// デバウンス済みローカル走査専用。論理Action・マクロ・リモート入力を渡さない。
// eligibleは用途限定解除、他の承認との非競合、通常送信の空き等を示す内部証拠とする。
class OathPhysicalTrigger {
	OathPhysicalContext context_{};
	std::uint64_t last_=0,pressedAt_=0,id_=0;
	unsigned key_=0;
	bool seen_=false,armed_=false,released_=false;
	void reset(){ armed_=released_=false; id_=0; key_=0; pressedAt_=0; }
public:
	static constexpr std::uint64_t MaxGapMs=100,MaxHoldMs=5000;
	void cancel(){ reset(); seen_=false; context_={}; }
	// 単独キーの新規押下と全解放を同じ世代内で検出し、一度だけ選択を返す。
	template<std::size_t Capacity> OathPhysicalSelection sample(const OathKeyBindings<Capacity>& bindings,const OathPhysicalContext& c,std::uint64_t localPressed,std::uint64_t now,bool eligible,bool complete=true){
		if(!eligible || !c.connection || !c.lease || c.layer>=32 || c.binding!=bindings.generation()){ cancel(); return {}; }
		if(!seen_ || !(context_==c) || now<last_ || now-last_>MaxGapMs){ reset(); seen_=true; context_=c; last_=now; armed_=localPressed==0; return {}; }
		last_=now;
		if(id_){
			if(now-pressedAt_>=MaxHoldMs || bindings.lookup(c.layer,key_)!=id_){ reset(); return {}; }
			if(!localPressed){ if(!complete){ released_=true; return {}; } const OathPhysicalSelection result{id_,key_,c}; reset(); armed_=true; return result; }
			if(released_ || localPressed!=(std::uint64_t{1}<<key_)){ reset(); } return {};
		}
		if(!localPressed){ armed_=true; return {}; }
		if(!armed_){ return {}; } armed_=false;
		if(localPressed&(localPressed-1)){ return {}; }
		unsigned key=0; while(!(localPressed&(std::uint64_t{1}<<key))){ ++key; }
		id_=bindings.lookup(c.layer,key); key_=key; pressedAt_=now; return {};
	}
};
}
