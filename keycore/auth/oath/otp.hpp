#pragma once
#include "../secret/secret_buffer.hpp"
#include <mbedtls/md.h>
#include "oath_code_cleanup.hpp"
namespace keycore {
// コード生成の共通処理。秘密の取得・物理承認・カウンター永続化は呼び出し側で行う。
enum class OtpHash { Sha1, Sha256, Sha512 };
inline bool hotp(OtpHash hash,const std::uint8_t* secret,std::size_t size,std::uint64_t counter,unsigned digits,std::uint32_t& code){
	if(!secret || !size || size>128 || (digits!=6 && digits!=8)){ return false; }
	mbedtls_md_type_t type;
	switch(hash){
	case OtpHash::Sha1: { type=MBEDTLS_MD_SHA1; break; }
	case OtpHash::Sha256: { type=MBEDTLS_MD_SHA256; break; }
	case OtpHash::Sha512: { type=MBEDTLS_MD_SHA512; break; }
	default: { return false; }
	}
	const auto* info=mbedtls_md_info_from_type(type);
	if(!info){ return false; }
	std::uint8_t challenge[8];
	for(unsigned i=0;i<8;++i){ challenge[7-i]=static_cast<std::uint8_t>(counter>>(8*i)); }
	SecretBuffer<64> digest;
	const auto length=mbedtls_md_get_size(info);
	if(length<20 || length>digest.size() || mbedtls_md_hmac(info,secret,size,challenge,sizeof(challenge),digest.data())!=0){ return false; }
	const auto* p=digest.data()+(digest.data()[length-1]&15);
	std::uint32_t value=(static_cast<std::uint32_t>(p[0]&127)<<24)|(static_cast<std::uint32_t>(p[1])<<16)|(static_cast<std::uint32_t>(p[2])<<8)|p[3]; OathCodeCleanup cleanup(value);
	std::uint32_t modulus=1000000; if(digits==8){ modulus=100000000; }
	code=value%modulus; return true;
}
inline bool totp(OtpHash hash,const std::uint8_t* secret,std::size_t size,std::uint64_t unixSeconds,std::uint64_t origin,std::uint32_t period,unsigned digits,std::uint32_t& code){
	if(!period || unixSeconds<origin){ return false; }
	return hotp(hash,secret,size,(unixSeconds-origin)/period,digits,code);
}
}
