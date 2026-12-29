#include "scp03_crypto.h"
#include <mbedtls/aes.h>
#include <mbedtls/cmac.h>
#include <mbedtls/platform_util.h>
#include <stddef.h>
#include <string.h>

#if !SSS_HAVE_HOSTCRYPTO_USER || !SSS_HAVE_SCP_SCP03_SSS || !SSS_HAVE_SE05X_AUTH_AESKEY || !SSSFTR_SE05X_AuthSession
#error Unsupported NXP configuration
#endif
// NXPホストAPIは汎用領域を実装型へ変換する。サイズと整列を両方確認する。
#define CHECK_STORAGE(base, impl) _Static_assert(sizeof(base)>=sizeof(impl) && _Alignof(base)>=_Alignof(impl), "NXP storage mismatch")
CHECK_STORAGE(sss_object_t,sss_user_impl_object_t);
_Static_assert(offsetof(sss_object_t,keyStore)==offsetof(sss_user_impl_object_t,keyStore),"key store offset");
_Static_assert(offsetof(sss_key_store_t,session)==offsetof(sss_user_impl_key_store_t,session),"session offset");
_Static_assert(_Alignof(sss_key_store_t)<=_Alignof(sss_user_impl_key_store_t),"key store alignment");
_Static_assert(_Alignof(sss_session_t)<=_Alignof(sss_user_impl_session_t),"session alignment");
CHECK_STORAGE(sss_rng_context_t,sss_user_impl_rng_context_t);
CHECK_STORAGE(sss_mac_t,sss_user_impl_mac_t);
CHECK_STORAGE(sss_symmetric_t,sss_user_impl_symmetric_t);
_Static_assert(sizeof(((sss_user_impl_object_t*)0)->key)==16,"AES-128 only");

void kc_scp_init(kc_scp_host* h,const uint8_t* challenge){
	memset(h,0,sizeof(*h));
	h->session.subsystem=kType_SSS_Software;
	h->session.ptr=h;
	h->store.session=&h->session;
	memcpy(h->challenge,challenge,sizeof(h->challenge));
	h->fresh=true;
}

void kc_scp_key(kc_scp_host* h,sss_object_t* object,const uint8_t* value){
	memset(object,0,sizeof(*object));
	sss_user_impl_object_t* k=(sss_user_impl_object_t*)object;
	k->keyStore=&h->store;
	if(value){ memcpy(k->key,value,16); k->contents_size=16; }
}

sss_status_t sss_user_impl_key_store_set_key(sss_user_impl_key_store_t* store,sss_user_impl_object_t* k,
	const uint8_t* data,size_t len,size_t bits,void* options,size_t n){
	if(!store || !k || store!=k->keyStore || !data || len!=16 || bits!=128 || options || n || k->contents_size){
		return kStatus_SSS_Fail;
	}
	memcpy(k->key,data,16);
	k->contents_size=16;
	return kStatus_SSS_Success;
}

sss_status_t sss_user_impl_rng_context_init(sss_user_impl_rng_context_t* c,sss_user_impl_session_t* s){
	if(!c || !s || !s->ptr){ return kStatus_SSS_Fail; }
	c->session=s;
	return kStatus_SSS_Success;
}

sss_status_t sss_user_impl_rng_get_random(sss_user_impl_rng_context_t* c,uint8_t* out,size_t n){
	if(!c || !c->session || !out || n!=8){ return kStatus_SSS_Fail; }
	kc_scp_host* h=c->session->ptr;
	if(!h || !h->fresh){ return kStatus_SSS_Fail; }
	h->fresh=false;
	memcpy(out,h->challenge,n);
	mbedtls_platform_zeroize(h->challenge,n);
	return kStatus_SSS_Success;
}

sss_status_t sss_user_impl_rng_context_free(sss_user_impl_rng_context_t* c){
	mbedtls_platform_zeroize(c,sizeof(*c));
	return kStatus_SSS_Success;
}

static bool valid(sss_user_impl_session_t* s,sss_user_impl_object_t* k){
	return s && s->ptr && k && k->keyStore && k->keyStore->session==s && k->contents_size==16;
}

sss_status_t sss_user_impl_symmetric_context_init(sss_user_impl_symmetric_t* c,sss_user_impl_session_t* s,
	sss_user_impl_object_t* k,sss_algorithm_t algorithm,sss_mode_t mode){
	if(!c || !valid(s,k) || algorithm!=kAlgorithm_SSS_AES_CBC ||
		(mode!=kMode_SSS_Encrypt && mode!=kMode_SSS_Decrypt)){ return kStatus_SSS_Fail; }
	memset(c,0,sizeof(*c));
	c->session=s; c->keyObject=k; c->mode=mode; c->algorithm=algorithm;
	return kStatus_SSS_Success;
}

sss_status_t sss_user_impl_cipher_one_go(sss_user_impl_symmetric_t* c,uint8_t* iv,size_t ivLen,
	const uint8_t* src,uint8_t* dst,size_t n){
	if(!c || !valid(c->session,c->keyObject) || !iv || ivLen!=16 || !src || !dst || !n || n%16 || n>96){
		return kStatus_SSS_Fail;
	}
	const bool enc=c->mode==kMode_SSS_Encrypt;
	mbedtls_aes_context aes;
	mbedtls_aes_init(&aes);
	int error=enc?mbedtls_aes_setkey_enc(&aes,c->keyObject->key,128):mbedtls_aes_setkey_dec(&aes,c->keyObject->key,128);
	if(!error){ error=mbedtls_aes_crypt_cbc(&aes,enc?MBEDTLS_AES_ENCRYPT:MBEDTLS_AES_DECRYPT,n,iv,src,dst); }
	mbedtls_aes_free(&aes);
	return error?kStatus_SSS_Fail:kStatus_SSS_Success;
}

void sss_user_impl_symmetric_context_free(sss_user_impl_symmetric_t* c){ mbedtls_platform_zeroize(c,sizeof(*c)); }

sss_status_t sss_user_impl_mac_context_init(sss_user_impl_mac_t* c,sss_user_impl_session_t* s,
	sss_user_impl_object_t* k,sss_algorithm_t algorithm,sss_mode_t mode){
	if(!c || !valid(s,k) || algorithm!=kAlgorithm_SSS_CMAC_AES || mode!=kMode_SSS_Mac){ return kStatus_SSS_Fail; }
	memset(c,0,sizeof(*c));
	c->session=s; c->keyObject=k; c->mode=mode; c->algorithm=algorithm;
	return kStatus_SSS_Success;
}

// 一つのセッションで同期的に処理する。途中終了しても動的なMACコンテキストを残さない。
sss_status_t sss_user_impl_mac_init(sss_user_impl_mac_t* c){
	if(!c || !valid(c->session,c->keyObject)){ return kStatus_SSS_Fail; }
	kc_scp_host* h=c->session->ptr;
	mbedtls_platform_zeroize(h->message,sizeof(h->message));
	c->cache_dataLen=0;
	return kStatus_SSS_Success;
}

sss_status_t sss_user_impl_mac_update(sss_user_impl_mac_t* c,const uint8_t* data,size_t n){
	if(!c || !valid(c->session,c->keyObject) || !data){ return kStatus_SSS_Fail; }
	kc_scp_host* h=c->session->ptr;
	if(c->cache_dataLen>sizeof(h->message) || n>sizeof(h->message)-c->cache_dataLen){ return kStatus_SSS_Fail; }
	memcpy(h->message+c->cache_dataLen,data,n);
	c->cache_dataLen+=n;
	return kStatus_SSS_Success;
}

sss_status_t sss_user_impl_mac_one_go(sss_user_impl_mac_t* c,const uint8_t* data,size_t n,uint8_t* out,size_t* size){
	if(!c || !valid(c->session,c->keyObject) || !data || !n || n>128 || !out || !size || *size<16){
		return kStatus_SSS_Fail;
	}
	const mbedtls_cipher_info_t* cipher=mbedtls_cipher_info_from_type(MBEDTLS_CIPHER_AES_128_ECB);
	if(!cipher || mbedtls_cipher_cmac(cipher,c->keyObject->key,128,data,n,out)){ return kStatus_SSS_Fail; }
	*size=16;
	return kStatus_SSS_Success;
}

sss_status_t sss_user_impl_mac_finish(sss_user_impl_mac_t* c,uint8_t* out,size_t* size){
	if(!c || !valid(c->session,c->keyObject)){ return kStatus_SSS_Fail; }
	kc_scp_host* h=c->session->ptr;
	const sss_status_t status=sss_user_impl_mac_one_go(c,h->message,c->cache_dataLen,out,size);
	mbedtls_platform_zeroize(h->message,sizeof(h->message));
	c->cache_dataLen=0;
	return status;
}

void sss_user_impl_mac_context_free(sss_user_impl_mac_t* c){ mbedtls_platform_zeroize(c,sizeof(*c)); }
