#pragma once
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/x509_crt.h>
#include <mbedtls/pk.h>

namespace {
struct Der { Word size; Byte data[768]; };
struct Pair { Der certificate; Byte scalar[32]; };
struct Random {
	mbedtls_ctr_drbg_context ctx;
	Byte* entropy;
	std::size_t left=64;
	static int take(void* ctx,Byte* data,std::size_t n){
		auto& self=*static_cast<Random*>(ctx);
		if(n>self.left){ return -1; }
		std::copy_n(self.entropy,n,data);
		mbedtls_platform_zeroize(self.entropy,n);
		self.entropy+=n;
		self.left-=n;
		return 0;
	}
	explicit Random(Byte* p):entropy(p){
		mbedtls_ctr_drbg_init(&ctx);
		mbedtls_ctr_drbg_set_entropy_len(&ctx,48);
		TLS_CHECK(mbedtls_ctr_drbg_seed(&ctx,take,this,nullptr,0));
	}
	~Random(){ mbedtls_ctr_drbg_free(&ctx); }
	bool operator()(Byte* p,std::size_t n){ return !mbedtls_ctr_drbg_random(&ctx,p,n); }
};
struct Identity {
	mbedtls_pk_context key;
	mbedtls_x509_crt cert,ca;
	Identity(){ mbedtls_pk_init(&key); mbedtls_x509_crt_init(&cert); mbedtls_x509_crt_init(&ca); }
	~Identity(){ mbedtls_pk_free(&key); mbedtls_x509_crt_free(&cert); mbedtls_x509_crt_free(&ca); }
	void load(const Der& authority,const Der& leaf,const Key& scalar,Random& rng){
		REQUIRE(authority.size<=sizeof(authority.data) && leaf.size<=sizeof(leaf.data));
		TLS_CHECK(mbedtls_x509_crt_parse_der(&ca,authority.data,authority.size));
		TLS_CHECK(mbedtls_x509_crt_parse_der(&cert,leaf.data,leaf.size));
		TLS_CHECK(mbedtls_pk_setup(&key,mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY)));
		auto* ec=mbedtls_pk_ec(key);
		TLS_CHECK(mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1,ec,scalar.data(),scalar.size()));
		TLS_CHECK(mbedtls_ecp_keypair_calc_public(ec,mbedtls_ctr_drbg_random,&rng.ctx));
	}
};
}
