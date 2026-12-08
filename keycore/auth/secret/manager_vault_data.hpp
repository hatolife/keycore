#pragma once
#include "secret_buffer.hpp"
#include <mbedtls/hkdf.h>
#include <array>
#include <algorithm>
#include <functional>
namespace keycore {
struct VaultDataBinding {
	std::array<std::uint8_t,16> vault{};
	std::uint32_t record=0;
	std::uint32_t generation=0;
};
namespace vault_data_detail {
constexpr std::size_t HeaderSize=33, NonceSize=12, TagSize=16, MaxPayload=4096;
inline bool nonzero(const std::uint8_t* p,std::size_t n){ std::uint8_t value=0; for(std::size_t i=0;i<n;++i){ value|=p[i]; } return value!=0; }
inline bool valid(const VaultDataBinding& b){ return b.record && b.generation && nonzero(b.vault.data(),b.vault.size()); }
inline void put32(std::uint8_t* out,std::uint32_t v){ for(unsigned i=0;i<4;++i){ out[i]=static_cast<std::uint8_t>(v>>(8*i)); } }
// 保存庫ID・論理レコードID・データ世代・固定長を認証する。鍵ラッピングの世代とは独立する。
inline std::array<std::uint8_t,HeaderSize> header(const VaultDataBinding& b,std::size_t size){
	std::array<std::uint8_t,HeaderSize> out{{'K','C','V','D',1}};
	std::copy(b.vault.begin(),b.vault.end(),out.begin()+5);
	put32(out.data()+21,b.record); put32(out.data()+25,b.generation); put32(out.data()+29,static_cast<std::uint32_t>(size)); return out;
}
// ランダムなDEKからレコード・世代専用の鍵を導出する。ラッピング鍵として使用しない。
inline bool derive(SecretBuffer<32>& key,const SecretBuffer<32>& dek,const std::array<std::uint8_t,HeaderSize>& h){
	const char label[]="KeyCore/Manager/v1/vault-data";
	std::array<std::uint8_t,sizeof(label)-1+HeaderSize> info{};
	std::copy_n(reinterpret_cast<const std::uint8_t*>(label),sizeof(label)-1,info.begin()); std::copy(h.begin(),h.end(),info.begin()+sizeof(label)-1);
	const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
	return md && nonzero(dek.data(),dek.size()) && mbedtls_hkdf_expand(md,dek.data(),dek.size(),info.data(),info.size(),key.data(),key.size())==0;
}
}
// 固定長レコード。可変長の符号化と複数レコード間の原子的保存は上位層で扱う。
template<std::size_t N> struct VaultDataImage {
	static_assert(N>0 && N<=vault_data_detail::MaxPayload,"invalid vault payload size");
	std::array<std::uint8_t,N+vault_data_detail::HeaderSize+vault_data_detail::NonceSize+vault_data_detail::TagSize> bytes{};
};
// RNGは暗号乱数を供給する。失敗時は出力を更新しない。再試行時もnonceを再利用しない。
template<std::size_t N,class Aead,class Rng> bool sealVaultData(VaultDataImage<N>& out,const VaultDataBinding& binding,const SecretBuffer<32>& dek,const SecretBuffer<N>& plaintext,Aead& aead,Rng&& rng){
	using namespace vault_data_detail;
	if(!valid(binding) || dek.data()==plaintext.data()){ return false; }
	const auto h=header(binding,N); SecretBuffer<32> key;
	if(!derive(key,dek,h)){ return false; }
	VaultDataImage<N> candidate; auto* p=candidate.bytes.data(); std::copy(h.begin(),h.end(),p);
	auto* nonce=p+HeaderSize; auto* cipher=nonce+NonceSize; auto* tag=cipher+N;
	if(!rng(nonce,NonceSize) || !nonzero(nonce,NonceSize) || !aead.seal(key.data(),nonce,h.data(),h.size(),plaintext.data(),N,cipher,tag)){ return false; }
	out=candidate; return true;
}
namespace vault_data_detail {
// 呼出し元が非公開の一時領域を所有する経路。AEAD失敗時の途中平文も消去する。
template<std::size_t N,class Aead> bool openScratch(SecretBuffer<N>& out,const VaultDataBinding& expected,const SecretBuffer<32>& dek,const std::uint8_t* image,std::size_t size,Aead& aead){
	static_assert(N>0 && N<=MaxPayload,"invalid vault payload size");
	if(out.data()==dek.data()){ return false; }
	out.clear();
	if(!valid(expected) || !image || size!=N+HeaderSize+NonceSize+TagSize){ return false; }
	const std::less<const std::uint8_t*> less{};
	if(less(image,out.data()+N) && less(out.data(),image+size)){ return false; }
	const auto h=header(expected,N);
	if(!std::equal(h.begin(),h.end(),image)){ return false; }
	const auto* nonce=image+HeaderSize; const auto* cipher=nonce+NonceSize; const auto* tag=cipher+N;
	if(!nonzero(nonce,NonceSize)){ return false; }
	SecretBuffer<32> key;
	if(!derive(key,dek,h) || !aead.open(key.data(),nonce,h.data(),h.size(),cipher,N,tag,out.data())){ out.clear(); return false; }
	return true;
}
} // namespace vault_data_detail
// 最新の期待世代は外部の信頼済み保存層から渡す。検証完了まで出力へ平文を書き込まない。
template<std::size_t N,class Aead> bool openVaultData(SecretBuffer<N>& out,const VaultDataBinding& expected,const SecretBuffer<32>& dek,const std::uint8_t* image,std::size_t size,Aead& aead){
	if(out.data()==dek.data()){ return false; }
	out.clear(); SecretBuffer<N> candidate;
	if(!vault_data_detail::openScratch(candidate,expected,dek,image,size,aead)){ return false; }
	std::copy_n(candidate.data(),N,out.data()); return true;
}
}
