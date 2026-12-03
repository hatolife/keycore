#pragma once
#include "manager_vault_anchored_snapshot.hpp"
namespace keycore {
// 台帳・照合表の一体化された内部文書だけを扱う。UIへの公開や生識別子の取得は行わない。
// Validatorは信頼済みの0032形式検査・遷移検査、GuardはSecure認証・排他・鍵寿命の検査とする。
// Storeの全操作は呼出し側が同じ排他区間で実行する。独立アンカーなしの代用は認めない。
namespace vault_inventory_detail {
template<std::size_t N,std::size_t Capacity,std::uint32_t Id,class Store> class InventoryRecord {
	static_assert(Capacity>0 && Capacity<=N && Id!=0,"invalid inventory record geometry");
	Store& store_;
	bool fault_=false;
	static const VaultSnapshotRecord* find(const typename Store::Records& records){
		for(const auto& record:records){ if(record.id==Id){ return &record; } }
		return nullptr;
	}
public:
	explicit InventoryRecord(Store& store):store_(store){}
	InventoryRecord(const InventoryRecord&)=delete;
	InventoryRecord& operator=(const InventoryRecord&)=delete;
	// 認証済み最新世代の内部文書を専用一時バッファに返す。失敗時は空にする。
	template<class Aead,class Validator,class Guard> bool load(SecretBuffer<Capacity>& out,std::size_t& size,std::uint32_t& generation,const SecretBuffer<32>& dek,Aead& aead,Validator& validator,Guard guard){
		size=0; generation=0;
		if(out.data()==dek.data()){ return false; }
		out.clear();
		SecretBuffer<N> snapshot; typename Store::Records records{}; std::uint32_t current=0;
		if(fault_ || !guard() || !store_.load(snapshot,current,dek,aead,guard) || !store_.decode(records,snapshot)){ return false; }
		const auto* record=find(records);
		if(!record || !record->size || record->size>Capacity || !validator.valid(record->data,record->size) || !guard()){ return false; }
		std::copy_n(record->data,record->size,out.data()); size=record->size; generation=current; return true;
	}
	// 選択時の保存世代と現在の台帳を確認し、他レコードを維持して一括コミットする。
	template<class Aead,class Rng,class Validator,class Guard> OwnerLogWrite replace(std::uint32_t expected,const SecretBuffer<Capacity>& candidate,std::size_t size,const SecretBuffer<32>& dek,Aead& aead,Rng& rng,Validator& validator,Guard guard){
		if(fault_){ return OwnerLogWrite::Uncertain; }
		if(!guard()){ return OwnerLogWrite::Denied; }
		if(!expected || expected==0xffffffffu || !size || size>Capacity || candidate.data()==dek.data()){ return OwnerLogWrite::Failed; }
		SecretBuffer<N> snapshot; typename Store::Records records{}; std::uint32_t current=0;
		if(!store_.load(snapshot,current,dek,aead,guard) || !store_.decode(records,snapshot)){ return OwnerLogWrite::Failed; }
		if(current!=expected){ return OwnerLogWrite::Conflict; }
		const auto* old=find(records);
		if(!old || !old->size || old->size>Capacity || !validator.valid(old->data,old->size) || !validator.valid(candidate.data(),size) || !validator.transition(old->data,old->size,candidate.data(),size)){ return OwnerLogWrite::Failed; }
		if(!guard()){ return OwnerLogWrite::Denied; }
		for(auto& record:records){ if(record.id==Id){ record.data=candidate.data(); record.size=size; } }
		const auto result=store_.replace(expected,dek,records,aead,rng,guard);
		if(result==OwnerLogWrite::Uncertain){ fault_=true; }
		return result;
	}
};
} // namespace vault_inventory_detail
// 既存の独立アンカー用APIを維持する。
template<std::size_t N,std::size_t Count,std::size_t Capacity,std::uint32_t Id,std::size_t Page,class Backend,class Auth,class Anchor,class Virgin> class VaultInventoryRecord:public vault_inventory_detail::InventoryRecord<N,Capacity,Id,VaultAnchoredSnapshotStore<N,Count,Page,Backend,Auth,Anchor,Virgin>> {
	using Base=vault_inventory_detail::InventoryRecord<N,Capacity,Id,VaultAnchoredSnapshotStore<N,Count,Page,Backend,Auth,Anchor,Virgin>>;
public:
	using Base::Base;
};
// 所有者と同じペア確定経路で台帳を更新する。
template<std::size_t N,std::size_t Count,std::size_t Capacity,std::uint32_t Id,class Pair,class Virgin> using VaultPairedInventoryRecord=vault_inventory_detail::InventoryRecord<N,Capacity,Id,VaultPairedSnapshotStore<N,Count,Pair,Virgin>>;
}
