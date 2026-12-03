#pragma once
#include "manager_vault_wrap.hpp"
namespace keycore {
struct VaultKeySlots { WrappedVaultKey owner{}, recovery{}; };
namespace vault_recovery_detail {
template<class Rng> bool randomSecret(SecretBuffer<32>& out,Rng& rng){
	out.clear(); if(!rng(out.data(),out.size()) || !vault_wrap_detail::nonzero(out)){ out.clear(); return false; } return true;
}
inline VaultBinding recoveryBinding(VaultBinding binding){ binding.purpose=VaultUnlock::Recovery; return binding; }
template<class Aead,class Rng> bool prepare(VaultKeySlots& out,SecretBuffer<32>& token,const VaultBinding& owner,const SecretBuffer<32>& ownerKey,const SecretBuffer<32>& dek,const SecretBuffer<32>* previous,Aead& aead,Rng& rng){
	if(owner.purpose!=VaultUnlock::Owner || !vault_wrap_detail::valid(owner)){ return false; }
	SecretBuffer<32> next, recoveryKey;
	if(!randomSecret(next,rng) || mbedtls_ct_memcmp(next.data(),dek.data(),next.size())==0 || (previous && mbedtls_ct_memcmp(next.data(),previous->data(),next.size())==0) || !deriveRecoveryWrappingKey(next,recoveryKey)){ return false; }
	if(mbedtls_ct_memcmp(ownerKey.data(),recoveryKey.data(),recoveryKey.size())==0){ return false; }
	VaultKeySlots candidate;
	if(!wrapVaultKey(candidate.owner,owner,ownerKey,dek,aead,rng) || !wrapVaultKey(candidate.recovery,recoveryBinding(owner),recoveryKey,dek,aead,rng)){ return false; }
	out=candidate; std::copy_n(next.data(),next.size(),token.data()); return true;
}
}
// 初回登録の候補だけを生成する。tokenは内部の一時バッファに保持し、永続化と利用者による保管確認を別途行う。
template<class Aead,class Rng> bool prepareInitialVault(VaultKeySlots& out,SecretBuffer<32>& token,const VaultBinding& owner,const SecretBuffer<32>& ownerKey,Aead& aead,Rng&& rng){
	if(&token==&ownerKey){ return false; }
	token.clear(); if(owner.generation!=1){ return false; }
	SecretBuffer<32> dek;
	return vault_recovery_detail::randomSecret(dek,rng) && vault_recovery_detail::prepare(out,token,owner,ownerKey,dek,nullptr,aead,rng);
}
// 既存の独立復旧キーでDEKを認証付き復号し、新しい所有者鍵と新規復旧キーで候補を生成する。既存レコードは変更しない。
// 物理承認・試行制限・最新世代の照合・原子的保存・セッション失効は信頼済み上位処理の責務とする。
template<class Aead,class Rng> bool prepareVaultRecovery(VaultKeySlots& out,SecretBuffer<32>& token,const VaultKeySlots& current,const VaultBinding& owner,const SecretBuffer<32>& previous,const SecretBuffer<32>& newOwnerKey,Aead& aead,Rng&& rng){
	using namespace vault_recovery_detail;
	if(&token==&previous || &token==&newOwnerKey || &out==&current){ return false; }
	token.clear();
	if(owner.purpose!=VaultUnlock::Owner || !vault_wrap_detail::valid(owner) || owner.generation==0xffffffffu || !vault_wrap_detail::same(current.owner.binding,owner)){ return false; }
	SecretBuffer<32> recoveryKey,dek;
	if(!deriveRecoveryWrappingKey(previous,recoveryKey) || !unwrapVaultKey(dek,current.recovery,recoveryBinding(owner),recoveryKey,aead)){ return false; }
	auto next=owner; ++next.generation;
	return prepare(out,token,next,newOwnerKey,dek,&previous,aead,rng);
}
}
