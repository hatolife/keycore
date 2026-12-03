#pragma once
#include "manager_paired_views.hpp"
#include "manager_owner_store.hpp"
#include "manager_vault_transition.hpp"
namespace keycore {
// 初回だけを扱う専用アダプター。所有者画像の検証は既存ManagerOwnerStoreへ委譲する。
template<class Pair,class Permit,class Virgin> class ManagerPairedEnrollmentStore {
	using PairImage=typename Pair::Payload;
	using DataImage=decltype(PairImage::data);
	struct InitialLog {
		Pair& pair; const DataImage& data;
		OwnerLogState load(ManagerOwnerImage& out){ PairImage current; const auto s=pair.load(current); if(s==OwnerLogState::Ready){ out=current.owner; } return s; }
		template<class Guard> OwnerLogWrite append(const ManagerOwnerImage* expected,const ManagerOwnerImage& next,Guard guard){
			if(expected){ return OwnerLogWrite::Denied; }
			PairImage candidate; candidate.owner=next; candidate.data=data;
			return pair.append(nullptr,candidate,guard);
		}
	};
	Pair& pair_; Permit permit_; Virgin virgin_; const std::uint8_t limit_;
public:
	ManagerPairedEnrollmentStore(Pair& pair,Permit permit,Virgin virgin,std::uint8_t limit):pair_(pair),permit_(permit),virgin_(virgin),limit_(limit){}
	EnrollmentStoreState initialState(){
		ManagerPairedOwnerView<Pair> view(pair_); ManagerOwnerStore<ManagerPairedOwnerView<Pair>,Permit,Virgin> store(view,permit_,virgin_,limit_);
		return store.initialState();
	}
	// 呼出し元の初回準備方針が同一DEKで生成した暗号文のみを渡す。生のHTTP入力には公開しない。
	template<class Guard> EnrollmentCommit commitInitial(const InitialOwnerRecord& record,const DataImage& data,Guard guard){
		if(pair_.commitUncertain()){ return EnrollmentCommit::Uncertain; }
		InitialLog log{pair_,data}; ManagerOwnerStore<InitialLog,Permit,Virgin> store(log,permit_,virgin_,limit_);
		return store.commitInitial(record,guard);
	}
};
// 初回登録中は暗号文候補のみ保持する。DEKは準備中に生成・消去し、復旧キーは既存の確認手順で扱う。
// 製品の初期レコードは信頼済み固定スキーマの非機密既定値とし、参照先はPolicyの寿命中有効とする。
template<std::size_t N,std::size_t Count> class ManagerPairedInitialPolicy {
	VaultSnapshot<N,Count> format_; typename VaultSnapshot<N,Count>::Records records_; const std::uint32_t recordId_;
	VaultTransitionImages<N> images_{}; bool ready_=false;
public:
	ManagerPairedInitialPolicy(const std::array<VaultSnapshotSpec,Count>& specs,const typename VaultSnapshot<N,Count>::Records& records,std::uint32_t recordId):format_(specs),records_(records),recordId_(recordId){}
	void clear(){ images_={}; ready_=false; }
	template<class Aead,class Rng,class Guard> bool prepare(InitialOwnerRecord& record,SecretBuffer<32>& token,const VaultBinding& binding,const SecretBuffer<32>& ownerKey,Aead& aead,Rng& rng,Guard guard){
		clear();
		const VaultDataBinding data{binding.vault,recordId_,binding.generation};
		if(!prepareInitialVaultImages(images_,token,binding,data,ownerKey,format_,records_,aead,rng,guard)){ return false; }
		record.keys=images_.slots; ready_=true; return true;
	}
	template<class Store,class Guard> EnrollmentCommit commit(Store& store,const InitialOwnerRecord& record,Guard guard){
		if(!ready_ || record.keys!=images_.slots){ return EnrollmentCommit::Failed; }
		return store.commitInitial(record,images_.data.bytes,guard);
	}
};
}
