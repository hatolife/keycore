#pragma once
#include "secret_buffer.hpp"
#include <mbedtls/hkdf.h>
extern "C" {
#include <mbedtls/constant_time.h>
}
#include <array>
#include <algorithm>
namespace keycore {
enum class VaultUnlock : std::uint8_t { Owner=1, Recovery=2 };
struct VaultBinding {
	std::array<std::uint8_t,16> vault{};
	std::uint32_t generation=0;
	VaultUnlock purpose=VaultUnlock::Owner;
};
struct WrappedVaultKey {
	std::uint8_t version=0;
	VaultBinding binding{};
	std::array<std::uint8_t,12> nonce{};
	std::array<std::uint8_t,32> ciphertext{};
	std::array<std::uint8_t,16> tag{};
};
namespace vault_wrap_detail {
template<std::size_t N> bool nonzero(const std::array<std::uint8_t,N>& value){ for(auto b:value){ if(b){ return true; } } return false; }
inline bool nonzero(const SecretBuffer<32>& value){ for(std::size_t i=0;i<value.size();++i){ if(value.data()[i]){ return true; } } return false; }
inline bool valid(const VaultBinding& b){ return b.generation && nonzero(b.vault) && (b.purpose==VaultUnlock::Owner || b.purpose==VaultUnlock::Recovery); }
inline bool same(const VaultBinding& a,const VaultBinding& b){ return a.vault==b.vault && a.generation==b.generation && a.purpose==b.purpose; }
// 認証付きデータは構造体のメモリ配置に依存しない固定形式とする。
inline std::array<std::uint8_t,26> aad(const VaultBinding& b){
	std::array<std::uint8_t,26> out{{'K','C','V','W',1,static_cast<std::uint8_t>(b.purpose)}};
	std::copy(b.vault.begin(),b.vault.end(),out.begin()+6);
	for(unsigned i=0;i<4;++i){ out[22+i]=static_cast<std::uint8_t>(b.generation>>(8*i)); }
	return out;
}
}
// 暗号乱数で生成した256bitの復旧キーを保存庫保護専用の鍵へ変換する。人間が選んだ文字列には使用しない。
inline bool deriveRecoveryWrappingKey(const SecretBuffer<32>& recovery,SecretBuffer<32>& out){
	if(&recovery==&out){ return false; }
	out.clear(); if(!vault_wrap_detail::nonzero(recovery)){ return false; }
	const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
	const char label[]="KeyCore/Manager/v1/recovery-wrap";
	if(!md || mbedtls_hkdf_expand(md,recovery.data(),recovery.size(),reinterpret_cast<const unsigned char*>(label),sizeof(label)-1,out.data(),out.size())!=0){ out.clear(); return false; }
	return true;
}
// AEADはAES-256-GCMの固定長鍵・12byte nonce・16byte tagを扱う。rngは暗号乱数を供給し、失敗時は候補を破棄する。
template<class Aead,class Rng> bool wrapVaultKey(WrappedVaultKey& out,const VaultBinding& binding,const SecretBuffer<32>& protection,const SecretBuffer<32>& dek,Aead& aead,Rng&& rng){
	using namespace vault_wrap_detail;
	if(!valid(binding) || !nonzero(protection) || !nonzero(dek) || mbedtls_ct_memcmp(protection.data(),dek.data(),dek.size())==0){ return false; }
	WrappedVaultKey candidate{}; candidate.version=1; candidate.binding=binding;
	if(!rng(candidate.nonce.data(),candidate.nonce.size()) || !nonzero(candidate.nonce)){ return false; }
	const auto associated=aad(binding);
	if(!aead.seal(protection.data(),candidate.nonce.data(),associated.data(),associated.size(),dek.data(),candidate.ciphertext.data(),candidate.tag.data())){ return false; }
	out=candidate; return true;
}
// 期待する保存庫・最新資格情報世代・解除方式は信頼済み保存層から渡す。認証タグ検証前に平文を公開しない。
template<class Aead> bool unwrapVaultKey(SecretBuffer<32>& out,const WrappedVaultKey& record,const VaultBinding& expected,const SecretBuffer<32>& protection,Aead& aead){
	using namespace vault_wrap_detail;
	if(&out==&protection){ return false; }
	out.clear();
	if(record.version!=1 || !valid(expected) || !same(record.binding,expected) || !nonzero(record.nonce) || !nonzero(protection)){ return false; }
	SecretBuffer<32> candidate; const auto associated=aad(expected);
	if(!aead.open(protection.data(),record.nonce.data(),associated.data(),associated.size(),record.ciphertext.data(),record.tag.data(),candidate.data()) || !nonzero(candidate)){ return false; }
	std::copy_n(candidate.data(),candidate.size(),out.data()); return true;
}
}
