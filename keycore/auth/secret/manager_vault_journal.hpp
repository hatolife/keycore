#pragma once
#include "manager_vault_data.hpp"
#include <storage_journal.hpp>
namespace keycore {
enum class VaultStoreStep { Idle, Pending, Saved, Denied, Busy, Invalid, StorageError, Aborted, CommitUncertain };
// 暗号文だけを二重スロットへ保存する。バックエンドの排他と最新世代の信頼性は呼出し側の責務とする。
template<std::size_t N,std::size_t Page,class Backend> class VaultDataJournal {
	using Image=VaultDataImage<N>;
	using Journal=StorageJournal<N+vault_data_detail::HeaderSize+vault_data_detail::NonceSize+vault_data_detail::TagSize,Page>;
	Backend& backend_;
	Journal journal_;
	Image image_;
	VaultStoreStep state_=VaultStoreStep::Idle;
	VaultStoreStep finish(VaultStoreStep s){ state_=s; return s; }
	// 通常の更新失敗を初期化扱いにしない。初回書込みは全領域が消去済みの場合に限る。
	bool blank(){
		std::array<std::uint8_t,Page> page;
		for(unsigned slot=0;slot<2;++slot){ for(std::size_t offset=0;offset<Journal::slotBytes();offset+=Page){
			if(!backend_.read(slot,offset,page.data(),page.size()) || !std::all_of(page.begin(),page.end(),[](std::uint8_t b){ return b==0xff; })){ return false; }
		} }
		return true;
	}
	template<class Aead,class Rng,class Guard> VaultStoreStep stage(const VaultDataBinding& next,const SecretBuffer<32>& dek,const SecretBuffer<N>& plain,Aead& aead,Rng& rng,Guard& guard){
		if(!sealVaultData(image_,next,dek,plain,aead,rng)){ return finish(VaultStoreStep::Invalid); }
		if(!guard()){ return finish(VaultStoreStep::Denied); }
		if(!journal_.beginSave(backend_,image_.bytes)){ return finish(VaultStoreStep::StorageError); }
		return finish(VaultStoreStep::Pending);
	}
public:
	explicit VaultDataJournal(Backend& b):backend_(b){}
	VaultDataJournal(const VaultDataJournal&)=delete;
	VaultDataJournal& operator=(const VaultDataJournal&)=delete;
	static constexpr std::size_t slotBytes(){ return Journal::slotBytes(); }
	bool pending() const{ return journal_.pending(); }
	VaultStoreStep state() const{ return state_; }
	// 初回は専用の消去済み領域に世代1を作る。途中で中断された初回書込みは自動消去しない。
	template<class Aead,class Rng,class Guard> VaultStoreStep beginProvision(const VaultDataBinding& first,const SecretBuffer<32>& dek,const SecretBuffer<N>& plain,Aead& aead,Rng& rng,Guard guard){
		if(state_==VaultStoreStep::CommitUncertain){ return state_; }
		if(pending()){ return VaultStoreStep::Busy; }
		if(!guard()){ return finish(VaultStoreStep::Denied); }
		if(!vault_data_detail::valid(first) || first.generation!=1){ return finish(VaultStoreStep::Invalid); }
		if(!blank()){ return finish(VaultStoreStep::StorageError); }
		return stage(first,dek,plain,aead,rng,guard);
	}
	// 現用レコードの完全性を確認し、同じIDの次世代だけを書き込む。旧世代の上書きや周回を拒否する。
	template<class Aead,class Rng,class Guard> VaultStoreStep beginUpdate(const VaultDataBinding& current,const VaultDataBinding& next,const SecretBuffer<32>& dek,const SecretBuffer<N>& plain,Aead& aead,Rng& rng,Guard guard){
		if(state_==VaultStoreStep::CommitUncertain){ return state_; }
		if(pending()){ return VaultStoreStep::Busy; }
		if(!guard()){ return finish(VaultStoreStep::Denied); }
		if(!vault_data_detail::valid(current) || current.generation==0xffffffffu || next.generation!=current.generation+1 || current.record!=next.record || current.vault!=next.vault){ return finish(VaultStoreStep::Invalid); }
		{
			SecretBuffer<N> previous;
			if(!journal_.load(backend_,image_.bytes) || !openVaultData(previous,current,dek,image_.bytes.data(),image_.bytes.size(),aead)){ return finish(VaultStoreStep::StorageError); }
		}
		if(!guard()){ return finish(VaultStoreStep::Denied); }
		return stage(next,dek,plain,aead,rng,guard);
	}
	// 確定不明の場合は同一インスタンスで再操作せず、外部の信頼済み世代照合を要求する。
	// ガードは操作に拘束された本体側の生存許可を毎回確認する。コミット直前にも確認される。
	template<class Guard> VaultStoreStep advance(Guard guard){
		if(!pending()){ return state_; }
		switch(journal_.advanceSave(backend_,guard)){
		case JournalSaveStep::Pending: return state_;
		case JournalSaveStep::Saved: return finish(VaultStoreStep::Saved);
		case JournalSaveStep::Aborted: return finish(VaultStoreStep::Aborted);
		case JournalSaveStep::CommitUncertain: return finish(VaultStoreStep::CommitUncertain);
		default: return finish(VaultStoreStep::StorageError);
		}
	}
	void abort(){ if(pending()){ journal_.abortSave(); finish(VaultStoreStep::Aborted); } }
	// 認証済みの期待世代以外に自動でフォールバックしない。失敗時は出力を消去する。
	template<class Aead,class Guard> bool restore(SecretBuffer<N>& out,const VaultDataBinding& expected,const SecretBuffer<32>& dek,Aead& aead,Guard guard){
		if(out.data()==dek.data()){ return false; }
		out.clear();
		if(state_==VaultStoreStep::CommitUncertain){ return false; }
		if(pending() || !guard() || !journal_.load(backend_,image_.bytes) || !openVaultData(out,expected,dek,image_.bytes.data(),image_.bytes.size(),aead)){ return false; }
		if(!guard()){ out.clear(); return false; }
		return true;
	}
};
}
