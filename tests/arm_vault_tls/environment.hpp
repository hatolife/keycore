#pragma once
#include "../arm_vault/fixture.hpp"
#include "../../keycore/platform/rp2350/vault_password.hpp"
#include "../../keycore/auth/transport/manager_tls_mbedtls.hpp"
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/platform_time.h>

#undef REQUIRE
#define REQUIRE(x) do { if(!(x)){ report("failed_check",__LINE__); finish(1); } }while(false)
#include "../arm_common/pool.hpp"

namespace {
void check(int rc,Word line){ if(rc){ report("tls_error",static_cast<Word>(-rc)); report("at_line",line); finish(2); } }
#define TLS_CHECK(x) check((x),__LINE__)

Pool serverPool,clientPool;
Pool* currentPool=&serverPool;
struct ClientContext {
	ClientContext(){ REQUIRE(currentPool==&serverPool); currentPool=&clientPool; }
	~ClientContext(){ currentPool=&serverPool; }
};
extern "C" void* __wrap_calloc(std::size_t count,std::size_t n){ return currentPool->alloc(count,n); }
extern "C" void __wrap_free(void* p){ if(p){ currentPool->release(p); } }

// ゲスト内の架空時刻を証明書発行時刻に合わせる。実機のUTC信頼は別途必要。
Word utc,elapsed;
extern "C" mbedtls_ms_time_t mbedtls_ms_time(){ return ++elapsed; }
mbedtls_time_t currentTime(mbedtls_time_t* out){ if(out){ *out=utc; } return utc; }
struct Der { Word size; Byte data[768]; };
struct Pair { Der certificate; Byte scalar[32]; };
struct Input { Word epoch; Byte entropy[2][64]; Der ca; Pair server,client; };
static_assert(sizeof(Input)==2512,"test input layout");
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
// 2つのTLS端点をゲストの固定バッファで接続する。外部への入出力を持たない。
struct Queue {
	Byte bytes[8192];
	std::size_t size;
};
struct Link {
	Queue &out,&in;
	static int send(void* bio,const Byte* p,std::size_t n){
		auto& q=static_cast<Link*>(bio)->out;
		if(n>sizeof(q.bytes)-q.size){ return MBEDTLS_ERR_SSL_WANT_WRITE; }
		std::copy_n(p,n,q.bytes+q.size); q.size+=n;
		return static_cast<int>(n);
	}
	static int recv(void* bio,Byte* p,std::size_t n){
		auto& q=static_cast<Link*>(bio)->in;
		if(!q.size || !n){ return MBEDTLS_ERR_SSL_WANT_READ; }
		n=std::min(n,q.size);
		std::copy_n(q.bytes,n,p);
		q.size-=n;
		std::move(q.bytes+n,q.bytes+n+q.size,q.bytes);
		return static_cast<int>(n);
	}
};
}
