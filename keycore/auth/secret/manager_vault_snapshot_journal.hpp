#pragma once
#include "manager_vault_snapshot.hpp"
#include "manager_vault_journal.hpp"
namespace keycore {
// 同一DEKで保護するレコード群を1つのAEADとコミットマーカーで一括保存する。
template<std::size_t N,std::size_t Count,std::size_t Page,class Backend> class VaultSnapshotJournal {
	using Snapshot=VaultSnapshot<N,Count>;
	Snapshot format_;
	VaultDataJournal<N,Page,Backend> journal_;
	VaultStoreStep state_=VaultStoreStep::Idle;
	VaultStoreStep finish(VaultStoreStep s){ state_=s; return s; }
public:
	using Records=typename Snapshot::Records;
	VaultSnapshotJournal(Backend& b,const std::array<VaultSnapshotSpec,Count>& specs):format_(specs),journal_(b){}
	static constexpr std::size_t slotBytes(){ return VaultDataJournal<N,Page,Backend>::slotBytes(); }
	bool pending() const{ return journal_.pending(); }
	VaultStoreStep state() const{ return state_; }
	// 初期化・更新とも許可リスト全体を指定する。未変更レコードも明示して保存する。
	template<class Aead,class Rng,class Guard> VaultStoreStep beginProvision(const VaultDataBinding& first,const SecretBuffer<32>& dek,const Records& records,Aead& aead,Rng& rng,Guard guard){
		if(state_==VaultStoreStep::CommitUncertain){ return state_; }
		if(pending()){ return VaultStoreStep::Busy; }
		if(!guard()){ return finish(VaultStoreStep::Denied); }
		SecretBuffer<N> candidate;
		if(!format_.encode(candidate,records)){ return finish(VaultStoreStep::Invalid); }
		return finish(journal_.beginProvision(first,dek,candidate,aead,rng,[&](){ return guard(); }));
	}
	template<class Aead,class Rng,class Guard> VaultStoreStep beginUpdate(const VaultDataBinding& current,const VaultDataBinding& next,const SecretBuffer<32>& dek,const Records& records,Aead& aead,Rng& rng,Guard guard){
		if(state_==VaultStoreStep::CommitUncertain){ return state_; }
		if(pending()){ return VaultStoreStep::Busy; }
		if(!guard()){ return finish(VaultStoreStep::Denied); }
		SecretBuffer<N> candidate;
		{
			Records previous{};
			if(!journal_.restore(candidate,current,dek,aead,[&](){ return guard(); }) || !format_.decode(previous,candidate)){ return finish(VaultStoreStep::StorageError); }
		}
		candidate.clear();
		if(!guard()){ return finish(VaultStoreStep::Denied); }
		if(!format_.encode(candidate,records)){ return finish(VaultStoreStep::Invalid); }
		return finish(journal_.beginUpdate(current,next,dek,candidate,aead,rng,[&](){ return guard(); }));
	}
	template<class Guard> VaultStoreStep advance(Guard guard){ if(!pending()){ return state_; } return finish(journal_.advance(guard)); }
	void abort(){ if(pending()){ journal_.abort(); finish(VaultStoreStep::Aborted); } }
	// 認証タグと内部形式の双方を確認するまで、呼出し元へ平文を返さない。
	template<class Aead,class Guard> bool restore(SecretBuffer<N>& out,const VaultDataBinding& expected,const SecretBuffer<32>& dek,Aead& aead,Guard guard){
		if(out.data()==dek.data()){ return false; }
		out.clear();
		if(state_==VaultStoreStep::CommitUncertain){ return false; }
		SecretBuffer<N> candidate; Records records{};
		if(!journal_.restore(candidate,expected,dek,aead,[&](){ return guard(); }) || !format_.decode(records,candidate) || !guard()){ return false; }
		std::copy_n(candidate.data(),N,out.data()); return true;
	}
	// 復元済みバッファから参照を取り出す。単独では暗号学的検証を行わない。
	bool decode(Records& records,const SecretBuffer<N>& snapshot) const{ return format_.decode(records,snapshot); }
};
}
