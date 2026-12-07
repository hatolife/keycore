#pragma once
#include "record.hpp"
#include "../secret/manager_vault_anchored_snapshot.hpp"
namespace keycore {
// 解除済みDEK・排他・許可を借用する内部アダプター。保存庫解除や物理承認は呼出し側が担当する。
// 単一実行文脈で、Storeは独立アンカーによる確定世代の比較交換を提供する。
template<std::size_t N,class Store,class Aead,class Rng,class Guard> class OathVaultRecordStore {
	Store& store_;
	const SecretBuffer<32>& dek_;
	Aead& aead_;
	Rng& rng_;
	Guard guard_;
	struct State { typename Store::Records records{}; std::uint32_t generation=0; std::size_t index=0; bool attempted=false; };
	State* active_=nullptr;
	struct Release { State*& active; ~Release(){ active=nullptr; } };
public:
	OathVaultRecordStore(Store& store,const SecretBuffer<32>& dek,Aead& aead,Rng& rng,Guard guard):store_(store),dek_(dek),aead_(aead),rng_(rng),guard_(guard){}
	OathVaultRecordStore(const OathVaultRecordStore&)=delete;
	OathVaultRecordStore& operator=(const OathVaultRecordStore&)=delete;
	// 平文はこの呼出しの寿命に限定し、IDに対応するレコードだけを渡す。
	template<class Fn> bool withRecord(std::uint64_t id,Fn fn){
		if(active_ || !id || id>UINT32_MAX || !guard_()){ return false; }
		SecretBuffer<N> snapshot; State state;
		if(!store_.load(snapshot,state.generation,dek_,aead_,guard_) || !state.generation || !store_.decode(state.records,snapshot)){ return false; }
		for(std::size_t i=0;i<state.records.size();++i){
			const auto& r=state.records[i];
			if(r.id!=id){ continue; }
			OathRecordView view;
			if(!viewOathRecord(r.data,r.size,view,true) || !guard_()){ return false; }
			state.index=i; active_=&state; Release release{active_};
			return fn(r.data,r.size,state.generation) && guard_();
		}
		return false;
	}
	// 同じ借用内で一度だけ旧カウンターを照合し、認証済みスナップショットを比較交換する。
	bool advance(std::uint64_t id,std::uint64_t generation,std::uint64_t old,std::uint64_t next){
		if(!active_ || active_->attempted || !guard_()){ return false; }
		active_->attempted=true; auto& s=*active_; const auto& r=s.records[s.index];
		if(r.id!=id || s.generation!=generation || old==UINT64_MAX || next!=old+1 || r.size!=OathRecordBytes){ return false; }
		SecretBuffer<OathRecordBytes> candidate; std::copy_n(r.data,r.size,candidate.data());
		if(!advanceOathRecordCounter(candidate.data(),candidate.size(),old)){ return false; }
		auto records=s.records; records[s.index].data=candidate.data();
		return store_.replace(s.generation,dek_,records,aead_,rng_,guard_)==OwnerLogWrite::Saved && guard_();
	}
};
}
