#pragma once
#include "paired_data_transition.hpp"
#include "../secret/manager_paired_enrollment.hpp"
namespace keycore {
// ManagerEnrollment用の選択式初回登録方針。既存の所有者画像・二度の物理承認・復旧キー確認を再利用する。
// 初期一般レコードは非機密の信頼済み既定値とし、参照先はPolicyの寿命中有効とする。
template<std::size_t G,std::size_t O,std::size_t GC,std::size_t Slots,std::size_t Capacity> class OathPairedInitialPolicy {
	using GeneralFormat=VaultSnapshot<G,GC>;
	using OathFormat=VaultSnapshot<O,Slots+2>;
	using Registry=OathBoundRegistryRecords<Slots,Capacity>;
	GeneralFormat generalFormat_; typename GeneralFormat::Records generalRecords_;
	OathFormat oathFormat_; const std::array<std::uint32_t,Slots+2> ids_; Registry registry_;
	const std::uint32_t generalId_,oathId_;
	VaultSlotsImage keys_{}; typename OathPairedData<G,O>::Image data_{}; bool ready_=false;
public:
	OathPairedInitialPolicy(const std::array<VaultSnapshotSpec,GC>& generalSpecs,const typename GeneralFormat::Records& records,std::uint32_t generalId,const std::array<VaultSnapshotSpec,Slots+2>& oathSpecs,const std::array<std::uint32_t,Slots+2>& ids,std::uint32_t oathId,Registry registry):generalFormat_(generalSpecs),generalRecords_(records),oathFormat_(oathSpecs),ids_(ids),registry_(registry),generalId_(generalId),oathId_(oathId){}
	void clear(){ keys_={}; data_={}; ready_=false; }
	template<class Aead,class Rng,class Guard> bool prepare(InitialOwnerRecord& record,SecretBuffer<32>& token,const VaultBinding& binding,const SecretBuffer<32>& ownerKey,Aead& aead,Rng& rng,Guard guard){
		clear(); if(&token==&ownerKey){ return false; } token.clear();
		if(binding.purpose!=VaultUnlock::Owner || binding.generation!=1 || !vault_wrap_detail::valid(binding) || !guard()){ return false; }
		SecretBuffer<32> root,recovery; VaultKeySlots slots; VaultSlotsImage keys;
		const VaultDataBinding general{binding.vault,generalId_,1},oath{binding.vault,oathId_,1};
		if(!vault_recovery_detail::randomSecret(root,rng) || !guard() || !vault_recovery_detail::prepare(slots,recovery,binding,ownerKey,root,nullptr,aead,rng) || !encodeVaultSlots(keys,slots,binding) || !guard() || !prepareOathPairedData<G,O>(data_,general,oath,root,generalFormat_,generalRecords_,oathFormat_,ids_,registry_,aead,rng,guard) || !guard()){ clear(); return false; }
		keys_=record.keys=keys; std::copy_n(recovery.data(),recovery.size(),token.data()); ready_=true; return true;
	}
	template<class Store,class Guard> EnrollmentCommit commit(Store& store,const InitialOwnerRecord& record,Guard guard){
		if(!ready_ || record.keys!=keys_){ return EnrollmentCommit::Failed; }
		const auto result=store.commitInitial(record,data_,guard); clear(); return result;
	}
};
}
