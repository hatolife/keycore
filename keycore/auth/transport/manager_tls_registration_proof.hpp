#pragma once
#include "manager_tls_identity.hpp"
#include <mbedtls/ecp.h>
#include <algorithm>
namespace keycore {
// 独立した登録局の署名対象。TLS鍵自身の署名やネットワークから取得した登録局鍵を信頼根拠にしない。
using ManagerTlsRegistrationMessage=std::array<std::uint8_t,52>;
inline bool managerTlsRegistrationMessage(ManagerTlsRegistrationMessage& out,const ManagerTlsRegistration& r){
	out.fill(0);
	if(!r.device || !r.revision || std::all_of(r.fingerprint.begin(),r.fingerprint.end(),[](std::uint8_t b){return !b;})){ return false; }
	out[0]='K'; out[1]='C'; out[2]='T'; out[3]='R'; out[4]=1;
	for(unsigned i=0;i<8;++i){ out[8+i]=static_cast<std::uint8_t>(r.device>>(8*i)); }
	for(unsigned i=0;i<4;++i){ out[16+i]=static_cast<std::uint8_t>(r.revision>>(8*i)); }
	std::copy(r.fingerprint.begin(),r.fingerprint.end(),out.begin()+20); return true;
}
// expectedは独立した現用登録記録から得る。署名の真正性だけで最新世代・失効状態を判定しない。
// authorityは別経路で固定されたP-256公開鍵を使用し、Verify中に変更しない。
inline bool verifyManagerTlsRegistration(const ManagerTlsRegistration& expected,mbedtls_pk_context& authority,const std::uint8_t* signature,std::size_t size){
	ManagerTlsRegistrationMessage message{}; std::array<std::uint8_t,32> hash{};
	const auto type=mbedtls_pk_get_type(&authority);
	if(!signature || !size || size>72 || (type!=MBEDTLS_PK_ECKEY && type!=MBEDTLS_PK_ECDSA) || mbedtls_ecp_keypair_get_group_id(mbedtls_pk_ec(authority))!=MBEDTLS_ECP_DP_SECP256R1 || !managerTlsRegistrationMessage(message,expected) || mbedtls_sha256(message.data(),message.size(),hash.data(),0)!=0){ return false; }
	return mbedtls_pk_verify(&authority,MBEDTLS_MD_SHA256,hash.data(),hash.size(),signature,size)==0;
}
}
