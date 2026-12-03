#pragma once
#include "secret_buffer.hpp"
#include <mbedtls/hkdf.h>
#include <mbedtls/md.h>
#include <algorithm>
#include <array>
namespace keycore {
namespace inventory_binding_detail {
inline bool nonzero(const std::uint8_t* p,std::size_t n){ unsigned bits=0; for(std::size_t i=0;i<n;++i){ bits|=p[i]; } return bits!=0; }
struct HmacContext {
	mbedtls_md_context_t value;
	HmacContext(){ mbedtls_md_init(&value); }
	~HmacContext(){ mbedtls_md_free(&value); }
	HmacContext(const HmacContext&)=delete;
	HmacContext& operator=(const HmacContext&)=delete;
};
inline bool part(mbedtls_md_context_t& context,const std::uint8_t* data,std::size_t size){
	const std::uint8_t length[]={static_cast<std::uint8_t>(size>>8),static_cast<std::uint8_t>(size)};
	return mbedtls_md_hmac_update(&context,length,sizeof(length))==0 && mbedtls_md_hmac_update(&context,data,size)==0;
}
}
// ランダムDEKと保存庫IDから照合専用鍵を導出する。認証資格情報世代やデータ世代には依存させない。
inline bool deriveInventoryBindingKey(SecretBuffer<32>& out,const SecretBuffer<32>& dek,const std::array<std::uint8_t,16>& vault){
	using namespace inventory_binding_detail;
	if(&out==&dek){ return false; }
	out.clear();
	if(!nonzero(dek.data(),dek.size()) || !nonzero(vault.data(),vault.size())){ return false; }
	const char domain[]="KeyCore/Inventory/v1/binding-key";
	std::array<std::uint8_t,sizeof(domain)-1+16> info{};
	std::copy_n(reinterpret_cast<const std::uint8_t*>(domain),sizeof(domain)-1,info.data()); std::copy(vault.begin(),vault.end(),info.begin()+sizeof(domain)-1);
	const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
	if(!md || mbedtls_hkdf_expand(md,dek.data(),dek.size(),info.data(),info.size(),out.data(),out.size())!=0){ out.clear(); return false; }
	return true;
}
// 0032のkey_checkと同じ32byte HMAC値を生成する。JSON化は上位層で行う。
inline bool inventoryBindingKeyCheck(SecretBuffer<32>& out,const SecretBuffer<32>& key){
	if(&out==&key){ return false; }
	out.clear(); if(!inventory_binding_detail::nonzero(key.data(),key.size())){ return false; }
	const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); const char domain[]="KeyCore/Inventory/v1/key-check";
	if(!md || mbedtls_md_hmac(md,key.data(),key.size(),reinterpret_cast<const std::uint8_t*>(domain),sizeof(domain)-1,out.data())!=0){ out.clear(); return false; }
	return true;
}
// 個体認証済み32byte IDとCTAP検証済みの生識別子から0032互換のタグを作る。識別子を連結バッファへ複製しない。
// RP IDは製品カタログと同じ253byte以下。文字列・接続・cm権限は信頼済みCTAP内部層で検証済みとする。
inline bool inventoryBindingTag(SecretBuffer<32>& out,const SecretBuffer<32>& key,const std::array<std::uint8_t,32>& device,const std::uint8_t* rp,std::size_t rpSize,const std::uint8_t* credential,std::size_t credentialSize,const std::uint8_t* user,std::size_t userSize){
	using namespace inventory_binding_detail;
	if(&out==&key){ return false; }
	out.clear();
	if(!nonzero(key.data(),key.size()) || !nonzero(device.data(),device.size()) || !rp || !rpSize || rpSize>253 || !credential || !credentialSize || credentialSize>4096 || !user || !userSize || userSize>64){ return false; }
	const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256); HmacContext ctx; const char domain[]="KeyCore/Inventory/v1/binding";
	SecretBuffer<32> candidate;
	if(!md || mbedtls_md_setup(&ctx.value,md,1)!=0 || mbedtls_md_hmac_starts(&ctx.value,key.data(),key.size())!=0 || mbedtls_md_hmac_update(&ctx.value,reinterpret_cast<const std::uint8_t*>(domain),sizeof(domain))!=0 || !part(ctx.value,device.data(),device.size()) || !part(ctx.value,rp,rpSize) || !part(ctx.value,credential,credentialSize) || !part(ctx.value,user,userSize) || mbedtls_md_hmac_finish(&ctx.value,candidate.data())!=0){ return false; }
	std::copy_n(candidate.data(),candidate.size(),out.data()); return true;
}
}
