#pragma once
#include "manager_vault_format.hpp"
#include "manager_vault_data.hpp"
#include "manager_vault_snapshot.hpp"
namespace keycore {
// 資格情報側とデータ側の暗号化候補。平文DEKは返さない。
template<std::size_t N> struct VaultTransitionImages { VaultSlotsImage slots{}; VaultDataImage<N> data{}; };
namespace vault_transition_detail {
inline bool equal(const SecretBuffer<32>& a,const SecretBuffer<32>& b){ return mbedtls_ct_memcmp(a.data(),b.data(),a.size())==0; }
inline bool compatible(const VaultBinding& owner,const VaultDataBinding& data){ return owner.purpose==VaultUnlock::Owner && vault_wrap_detail::valid(owner) && vault_data_detail::valid(data) && owner.vault==data.vault; }
template<std::size_t N,class Aead,class Rng> bool build(VaultTransitionImages<N>& out,SecretBuffer<32>& token,const VaultBinding& owner,const VaultDataBinding& data,const SecretBuffer<32>& key,const SecretBuffer<32>& dek,const SecretBuffer<N>& plain,Aead& aead,Rng& rng){
	VaultKeySlots slots;
	return vault_recovery_detail::prepare(slots,token,owner,key,dek,nullptr,aead,rng) && encodeVaultSlots(out.slots,slots,owner) && sealVaultData(out.data,data,dek,plain,aead,rng);
}
}
// 初回用の候補生成だけを行う。製造状態、復旧キー保管確認、資格情報画像との不可分な確定は上位層の責務とする。
template<std::size_t N,std::size_t Count,class Aead,class Rng,class Guard> bool prepareInitialVaultImages(VaultTransitionImages<N>& out,SecretBuffer<32>& token,const VaultBinding& owner,const VaultDataBinding& data,const SecretBuffer<32>& key,const VaultSnapshot<N,Count>& format,const typename VaultSnapshot<N,Count>::Records& records,Aead& aead,Rng& rng,Guard guard){
	if(&token==&key){ return false; }
	token.clear();
	if(!guard() || !vault_transition_detail::compatible(owner,data) || owner.generation!=1 || data.generation!=1){ return false; }
	SecretBuffer<N> plain; SecretBuffer<32> dek,recovery; VaultTransitionImages<N> candidate;
	if(!format.encode(plain,records) || !vault_recovery_detail::randomSecret(dek,rng) || !guard() || !vault_transition_detail::build(candidate,recovery,owner,data,key,dek,plain,aead,rng) || !guard()){ return false; }
	out=candidate; std::copy_n(recovery.data(),recovery.size(),token.data()); return true;
}
// DEK漏洩等に備え全レコードを再暗号化する候補を生成する。通常の資格情報変更時のDEK維持とは別操作とする。
// currentと期待世代は認証済み最新ペアから取得する。oldKey/newKeyは信頼済み所有者認証処理からのみ渡す。
// transformは全レコードのDEK依存を検査し、必要な移行を行う信頼済み方針とする。無条件の維持を既定にしない。
// 復旧キー保管確認、資格情報画像の検証/原子的確定、鍵リース失効と旧Flashの扱いは上位層の責務とする。
template<std::size_t N,std::size_t Count,class Aead,class Rng,class Transform,class Guard> bool prepareVaultRekeyImages(VaultTransitionImages<N>& out,SecretBuffer<32>& token,const VaultTransitionImages<N>& current,const VaultBinding& owner,const VaultDataBinding& data,const SecretBuffer<32>& oldKey,const SecretBuffer<32>& newKey,const VaultSnapshot<N,Count>& format,Aead& aead,Rng& rng,Transform transform,Guard guard){
	using namespace vault_transition_detail;
	if(&token==&oldKey || &token==&newKey){ return false; }
	token.clear();
	if(&out==&current || !guard() || !compatible(owner,data) || owner.generation==0xffffffffu || data.generation==0xffffffffu || equal(oldKey,newKey)){ return false; }
	VaultKeySlots slots; SecretBuffer<32> oldDek,dek,recovery,recoveryKey,oldRecoveryDek; SecretBuffer<N> plain;
	if(!decodeVaultSlots(slots,owner,current.slots.data(),current.slots.size()) || !unwrapVaultKey(oldDek,slots.owner,owner,oldKey,aead) || !guard() || !openVaultData(plain,data,oldDek,current.data.bytes.data(),current.data.bytes.size(),aead)){ return false; }
	{ typename VaultSnapshot<N,Count>::Records views; if(!format.decode(views,plain)){ return false; } }
	if(!guard() || !vault_recovery_detail::randomSecret(dek,rng) || equal(dek,oldDek) || equal(dek,oldKey) || equal(dek,newKey)){ return false; }
	if(!guard() || !transform(plain,oldDek,dek) || !guard()){ return false; }
	{ typename VaultSnapshot<N,Count>::Records views; if(!format.decode(views,plain)){ return false; } }
	auto nextOwner=owner; auto nextData=data; ++nextOwner.generation; ++nextData.generation;
	VaultTransitionImages<N> candidate;
	if(!build(candidate,recovery,nextOwner,nextData,newKey,dek,plain,aead,rng) || equal(recovery,oldDek) || equal(recovery,oldKey) || equal(recovery,newKey) || !deriveRecoveryWrappingKey(recovery,recoveryKey)){ return false; }
	// 新しい復旧キーが旧復旧スロットを解除できる場合は再利用として拒否する。
	if(unwrapVaultKey(oldRecoveryDek,slots.recovery,vault_recovery_detail::recoveryBinding(owner),recoveryKey,aead) || !guard()){ return false; }
	out=candidate; std::copy_n(recovery.data(),recovery.size(),token.data()); return true;
}
}
