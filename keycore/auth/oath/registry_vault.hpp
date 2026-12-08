#pragma once
#include "registry_records.hpp"
#include "../secret/manager_owner_log.hpp"
#include "../secret/secret_buffer.hpp"
namespace keycore {
struct OathRegistryEntry { std::uint64_t id=0; OathMetadata metadata{}; };
// 解除済みDEKと操作対象に拘束された許可を借用する。単一実行文脈・共有排他下で使用する。
// Storeは認証済みスナップショットと独立アンカーによる原子的比較交換を提供する。
template<std::size_t N,std::size_t Slots,class Store,class Aead,class Rng,class Guard,class Registry=OathRegistryRecords<Slots>> class OathRegistryVault {
	using Records=typename Store::Records;
	Store& store_;
	const SecretBuffer<32>& dek_;
	Aead& aead_;
	Rng& rng_;
	Guard guard_;
	Registry registry_;
	bool busy_=false,physical_=false;
	unsigned layer_=0,key_=0;
	struct State { Records records{}; OathRegistryIndex<Slots> index; std::uint32_t generation=0; std::uint64_t id=0; bool attempted=false; };
	State* active_=nullptr;
	struct Release { bool& busy; State*& active; ~Release(){ active=nullptr; busy=false; } };
	bool load(SecretBuffer<N>& snapshot,State& s){ return guard_() && store_.load(snapshot,s.generation,dek_,aead_,guard_) && s.generation && store_.decode(s.records,snapshot) && registry_.decode(s.records,s.index) && guard_(); }
	OwnerLogWrite replace(State& s){
		if(!guard_()){ return OwnerLogWrite::Denied; }
		const auto result=store_.replace(s.generation,dek_,s.records,aead_,rng_,guard_);
		if(result==OwnerLogWrite::Saved && !guard_()){ return OwnerLogWrite::Uncertain; }
		return result;
	}
public:
	using Entry=OathRegistryEntry;
	using Entries=std::array<Entry,Slots>;
	OathRegistryVault(Store& store,const SecretBuffer<32>& dek,Aead& aead,Rng& rng,Guard guard,Registry registry=Registry{}):store_(store),dek_(dek),aead_(aead),rng_(rng),guard_(guard),registry_(registry){}
	OathRegistryVault(const OathRegistryVault&)=delete;
	OathRegistryVault& operator=(const OathRegistryVault&)=delete;
	// 物理取得の選択位置を固定し、同じ認証済みスナップショットで照合する。
	bool requirePhysicalBinding(unsigned layer,unsigned key){ if(busy_ || layer>=32 || key>=64){ return false; } physical_=true; layer_=layer; key_=key; return true; }
	// 真正な初回登録だけを許すStoreへ空の台帳を渡す。物理IDは信頼済み設定から供給する。
	OwnerLogWrite provisionEmpty(const std::array<std::uint32_t,std::tuple_size<Records>::value>& physicalIds){
		if(busy_ || !guard_()){ return OwnerLogWrite::Denied; }
		busy_=true; Release release{busy_,active_}; Records records{}; typename Registry::Image image{};
		if(records.size()!=physicalIds.size()){ return OwnerLogWrite::Failed; }
		std::uint32_t previous=0;
		for(std::size_t i=0;i<physicalIds.size();++i){ if(physicalIds[i]<=previous){ return OwnerLogWrite::Failed; } previous=physicalIds[i]; records[i].id=previous; }
		if(!registry_.initialize(records,image)){ return OwnerLogWrite::Failed; }
		const auto result=store_.provision(dek_,records,aead_,rng_,guard_);
		if(result==OwnerLogWrite::Saved && !guard_()){ return OwnerLogWrite::Uncertain; }
		return result;
	}
	// 用途限定解除の前に最新の保存庫全体を検証する。平文を返さない。
	bool verify(){
		if(busy_ || !guard_()){ return false; }
		busy_=true; Release release{busy_,active_}; SecretBuffer<N> snapshot; State s; return load(snapshot,s);
	}
	// 一覧にはシードと内部カウンターを含めない。失敗時に候補を残さない。
	bool list(Entries& out,std::uint32_t& generation){
		out={}; generation=0;
		if(busy_ || !guard_()){ return false; }
		busy_=true; Release release{busy_,active_}; SecretBuffer<N> snapshot; State s;
		if(!load(snapshot,s)){ return false; }
		for(std::size_t i=0;i<Slots;++i){
			const auto id=s.index.idAt(i); if(!id){ continue; }
			if(!readOathMetadata(s.records[i+1].data,s.records[i+1].size,out[i].metadata)){ out={}; return false; } out[i].id=id;
		}
		if(!guard_()){ out={}; return false; } generation=s.generation; return true;
	}
	// 登録IDは認証済み保存が確定し、許可が生存している場合だけ返す。
	OwnerLogWrite insert(std::uint32_t expected,const SecretBuffer<OathRecordBytes>& candidate,std::uint64_t& id){
		if(busy_ || !guard_()){ return OwnerLogWrite::Denied; }
		busy_=true; Release release{busy_,active_}; SecretBuffer<N> snapshot; State s; typename Registry::Image image{}; std::uint64_t next=0;
		if(!load(snapshot,s)){ return OwnerLogWrite::Failed; }
		if(s.generation!=expected){ return OwnerLogWrite::Conflict; }
		if(!registry_.insert(s.records,image,candidate.data(),candidate.size(),next)){ return OwnerLogWrite::Failed; }
		const auto result=replace(s); if(result==OwnerLogWrite::Saved){ id=next; } return result;
	}
	OwnerLogWrite erase(std::uint32_t expected,std::uint64_t id){
		if(busy_ || !guard_()){ return OwnerLogWrite::Denied; }
		busy_=true; Release release{busy_,active_}; SecretBuffer<N> snapshot; State s; typename Registry::Image image{};
		if(!load(snapshot,s)){ return OwnerLogWrite::Failed; }
		if(s.generation!=expected){ return OwnerLogWrite::Conflict; }
		if(!registry_.erase(s.records,image,id)){ return OwnerLogWrite::Failed; }
		return replace(s);
	}
	// 認証済み割当画像を取得する。失敗時は呼出し元が物理出力を禁止する。
	template<class Bindings> bool readBindings(Bindings& out,std::uint32_t& generation){
		generation=0; if(busy_ || !guard_()){ return false; }
		busy_=true; Release release{busy_,active_}; SecretBuffer<N> snapshot; State s;
		if(!load(snapshot,s) || !registry_.readBindings(s.records,out,guard_)){ return false; }
		generation=s.generation; return true;
	}
	// Manager向けに認証済み割当と許可物理位置だけを借用する。シードは出力しない。
	bool listBindingImage(std::uint8_t* out,std::size_t cap,std::size_t& written,std::uint32_t& generation,std::uint64_t& allowed){
		written=0; generation=0; allowed=0;
		if(busy_ || !Registry::SupportsBindings || !guard_()){ return false; }
		busy_=true; Release release{busy_,active_}; SecretBuffer<N> snapshot; State s;
		if(!load(snapshot,s) || !registry_.exportBindings(s.records,out,cap,written,allowed)){ return false; }
		if(!guard_()){ std::fill_n(out,written,0); written=0; allowed=0; return false; }
		generation=s.generation; return true;
	}
	// 固定ID・保存世代を照合し、シード・カウンター・割当を維持したまま認可条件だけを変更する。
	OwnerLogWrite changePolicy(std::uint32_t expected,std::uint64_t id,const OathRecordPolicy& policy){
		if(busy_ || !guard_()){ return OwnerLogWrite::Denied; }
		if(!id || !policy.valid()){ return OwnerLogWrite::Failed; }
		busy_=true; Release release{busy_,active_}; SecretBuffer<N> snapshot; State s;
		if(!load(snapshot,s)){ return OwnerLogWrite::Failed; }
		if(s.generation!=expected){ return OwnerLogWrite::Conflict; }
		const auto slot=s.index.find(id); if(slot==Slots){ return OwnerLogWrite::Conflict; }
		const auto& record=s.records[slot+1]; if(record.size!=OathRecordBytes){ return OwnerLogWrite::Failed; }
		SecretBuffer<OathRecordBytes> candidate; std::copy_n(record.data,record.size,candidate.data());
		if(!changeOathRecordPolicy(candidate.data(),candidate.size(),policy)){ return OwnerLogWrite::Failed; }
		if(std::equal(candidate.data(),candidate.data()+candidate.size(),record.data)){ return OwnerLogWrite::Saved; }
		s.records[slot+1].data=candidate.data(); return replace(s);
	}
	// 割当変更を他の台帳操作と同じ世代比較交換で保存する。現用RAMはここで変更しない。
	OwnerLogWrite setBinding(std::uint32_t expected,unsigned layer,unsigned key,std::uint64_t id){
		if(busy_ || !guard_()){ return OwnerLogWrite::Denied; }
		busy_=true; Release release{busy_,active_}; SecretBuffer<N> snapshot; State s; typename Registry::Image image{};
		if(!load(snapshot,s)){ return OwnerLogWrite::Failed; }
		if(s.generation!=expected){ return OwnerLogWrite::Conflict; }
		if(!registry_.setBinding(s.records,image,layer,key,id)){ return OwnerLogWrite::Failed; }
		return replace(s);
	}
	// 論理IDから現在の物理スロットを解決する。コールバックは信頼済み内部処理に限定する。
	template<class Fn> bool withRecord(std::uint64_t id,Fn fn){
		if(busy_ || !id || !guard_()){ return false; }
		busy_=true; Release release{busy_,active_}; SecretBuffer<N> snapshot; State s;
		if(!load(snapshot,s)){ return false; }
		const auto slot=s.index.find(id); if(slot==Slots || (physical_ && !registry_.matchesBinding(s.records,s.index,layer_,key_,id)) || !guard_()){ return false; }
		s.id=id; active_=&s; const auto& r=s.records[slot+1]; return fn(r.data,r.size,s.generation) && guard_();
	}
	// 借用中の同じID・世代・旧カウンターについて一度だけ原子的に保存する。
	bool advance(std::uint64_t id,std::uint64_t generation,std::uint64_t old,std::uint64_t next){
		if(!active_ || active_->attempted || !guard_()){ return false; }
		auto& s=*active_; s.attempted=true;
		if(s.id!=id || s.generation!=generation || old==UINT64_MAX || next!=old+1){ return false; }
		const auto slot=s.index.find(id); if(slot==Slots){ return false; }
		const auto r=s.records[slot+1]; if(r.size!=OathRecordBytes){ return false; }
		SecretBuffer<OathRecordBytes> candidate; std::copy_n(r.data,r.size,candidate.data());
		if(!advanceOathRecordCounter(candidate.data(),candidate.size(),old)){ return false; }
		s.records[slot+1].data=candidate.data(); const auto result=replace(s); s.records[slot+1].data=r.data; return result==OwnerLogWrite::Saved;
	}
};
}
