#pragma once
#include <mbedtls/gcm.h>
#include <cstddef>
#include <cstdint>
namespace keycore {
// AES-256-GCMのラッピング・データレコード用Mbed TLS接続。コンテキストは各操作で解放する。
class VaultMbedTlsAead {
	struct Context { mbedtls_gcm_context value; Context(){ mbedtls_gcm_init(&value); } ~Context(){ mbedtls_gcm_free(&value); } };
public:
	bool seal(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::uint8_t* out,std::uint8_t* tag){
		return seal(key,nonce,aad,size,in,32,out,tag);
	}
	bool seal(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::size_t length,std::uint8_t* out,std::uint8_t* tag){
		Context ctx;
		return mbedtls_gcm_setkey(&ctx.value,MBEDTLS_CIPHER_ID_AES,key,256)==0 && mbedtls_gcm_crypt_and_tag(&ctx.value,MBEDTLS_GCM_ENCRYPT,length,nonce,12,aad,size,in,out,16,tag)==0;
	}
	bool open(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,const std::uint8_t* tag,std::uint8_t* out){
		return open(key,nonce,aad,size,in,32,tag,out);
	}
	bool open(const std::uint8_t* key,const std::uint8_t* nonce,const std::uint8_t* aad,std::size_t size,const std::uint8_t* in,std::size_t length,const std::uint8_t* tag,std::uint8_t* out){
		Context ctx;
		return mbedtls_gcm_setkey(&ctx.value,MBEDTLS_CIPHER_ID_AES,key,256)==0 && mbedtls_gcm_auth_decrypt(&ctx.value,length,nonce,12,aad,size,tag,16,in,out)==0;
	}
};
}
