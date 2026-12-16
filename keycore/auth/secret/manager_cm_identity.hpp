#pragma once
#include <keycore/manager_cm_backend.hpp>
#include <mbedtls/sha256.h>
namespace keycore {
// 照合用SHA-256は内部専用。台帳の永続HMACタグとは別物であり、外部に公開しない。
struct ManagerCmIdentity {
	// 削除前の一意性検査用。RP/ユーザーの違う同一IDも拒否し、タグは保存・送信しない。
	bool credential(const ManagerCmRecord& raw,std::uint8_t (&out)[32]) const{
		std::memset(out,0,sizeof(out));
		if(!raw.valid() || mbedtls_sha256(raw.credential,raw.credentialSize,out,0)!=0){
			std::memset(out,0,sizeof(out)); return false;
		}
		return true;
	}
	bool operator()(const ManagerCmRecord& raw,std::uint8_t (&out)[32]) const{
		std::memset(out,0,sizeof(out));
		if(!raw.valid()){ return false; }
		mbedtls_sha256_context ctx; mbedtls_sha256_init(&ctx);
		const char domain[]="KeyCore/CM/v1/identity";
		auto part=[&](const std::uint8_t* p,std::size_t n){
			const std::uint8_t size[]={static_cast<std::uint8_t>(n>>8),static_cast<std::uint8_t>(n)};
			return mbedtls_sha256_update(&ctx,size,sizeof(size))==0 && mbedtls_sha256_update(&ctx,p,n)==0;
		};
		const bool ok=mbedtls_sha256_starts(&ctx,0)==0 && mbedtls_sha256_update(&ctx,reinterpret_cast<const std::uint8_t*>(domain),sizeof(domain))==0 && part(reinterpret_cast<const std::uint8_t*>(raw.display.rp.data),raw.display.rp.size) && part(raw.credential,raw.credentialSize) && part(raw.user,raw.userSize) && mbedtls_sha256_finish(&ctx,out)==0;
		mbedtls_sha256_free(&ctx); if(!ok){ std::memset(out,0,sizeof(out)); } return ok;
	}
};
}
