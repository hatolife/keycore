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
}
#include "identity.hpp"

namespace {
struct Input { Word epoch; Byte entropy[2][64]; Der ca; Pair server,client; };
static_assert(sizeof(Input)==2512,"test input layout");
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
