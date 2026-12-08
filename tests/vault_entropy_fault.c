#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { VAULT_X448_BYTES=56, PICOKEYS_OK=0, PICOKEYS_EXEC_ERROR=-1, PICOKEYS_WRONG_LENGTH=-2, MBEDTLS_ECP_DP_CURVE448=1, MBEDTLS_ECP_PF_UNCOMPRESSED=2, MBEDTLS_ECDH_OURS=3, MBEDTLS_ECDH_THEIRS=4 };
typedef struct { int grp,Q; } mbedtls_ecp_keypair;
typedef struct { int unused; } mbedtls_ecdh_context;
static unsigned step,fault,short_output,initialized,freed,reseeded;
static int result(void){ return ++step==fault ? -1 : 0; }
static void mbedtls_platform_zeroize(void *p,size_t n){ memset(p,0,n); }
static int keycore_rng_reseed(void){ ++reseeded; return result(); }
static int keycore_rng_available(void){ return result(); }
static int random_fill_iterator(void *p,unsigned char *out,size_t n){ (void)p; memset(out,0x71,n); return result(); }
typedef int (*rng_fn)(void *,unsigned char *,size_t);
static void mbedtls_ecp_keypair_init(mbedtls_ecp_keypair *k){ memset(k,0,sizeof(*k)); ++initialized; }
static void mbedtls_ecp_keypair_free(mbedtls_ecp_keypair *k){ (void)k; ++freed; }
static void mbedtls_ecdh_init(mbedtls_ecdh_context *c){ memset(c,0,sizeof(*c)); ++initialized; }
static void mbedtls_ecdh_free(mbedtls_ecdh_context *c){ (void)c; ++freed; }
static int mbedtls_ecp_gen_key(int group,mbedtls_ecp_keypair *k,rng_fn rng,void *p){ (void)group; (void)k; uint8_t raw[56]; assert(reseeded==1); return rng(p,raw,sizeof(raw)); }
static int write_output(size_t *len,uint8_t *out,size_t n){ memset(out,0xab,n); *len=n-(short_output==step+1); return result(); }
static int mbedtls_ecp_write_key_ext(mbedtls_ecp_keypair *k,size_t *len,uint8_t *out,size_t n){ (void)k; return write_output(len,out,n); }
static int mbedtls_ecp_point_write_binary(int *grp,int *q,int fmt,size_t *len,uint8_t *out,size_t n){ (void)grp; (void)q; (void)fmt; return write_output(len,out,n); }
static int mbedtls_ecp_group_load(int *g,int group){ (void)g; (void)group; return result(); }
static int mbedtls_ecp_read_key(int g,mbedtls_ecp_keypair *k,const uint8_t *p,size_t n){ (void)g; (void)k; (void)p; (void)n; return result(); }
static int mbedtls_ecp_point_read_binary(int *g,int *q,const uint8_t *p,size_t n){ (void)g; (void)q; (void)p; (void)n; return result(); }
static int mbedtls_ecdh_setup(mbedtls_ecdh_context *c,int g){ (void)c; (void)g; return result(); }
static int mbedtls_ecdh_get_params(mbedtls_ecdh_context *c,mbedtls_ecp_keypair *k,int who){ (void)c; (void)k; (void)who; return result(); }
static int mbedtls_ecdh_calc_secret(mbedtls_ecdh_context *c,size_t *len,uint8_t *out,size_t n,rng_fn rng,void *p){ (void)c; if(rng(p,out,n)!=0){ return -1; } return write_output(len,out,n); }
#include "vault_entropy_under_test.inc"

static void reset(unsigned inject,unsigned short_at){ step=initialized=freed=reseeded=0; fault=inject; short_output=short_at; }
static void check_value(const uint8_t *p,uint8_t value){ for(size_t i=0;i<VAULT_X448_BYTES;++i){ assert(p[i]==value); } }
static void test_generate(unsigned inject,unsigned short_at){
	uint8_t priv[56],pub[56]; memset(priv,0x55,sizeof(priv)); memset(pub,0x66,sizeof(pub)); reset(inject,short_at);
	int ret=vault_x448_generate(priv,pub); assert(ret==(inject?PICOKEYS_EXEC_ERROR:short_at?PICOKEYS_WRONG_LENGTH:PICOKEYS_OK));
	assert(reseeded==1 && initialized==freed && initialized==(inject==1?0u:1u));
	check_value(priv,ret?0:0xab); check_value(pub,ret?0:0xab);
}
static void test_shared(unsigned inject,unsigned short_at){
	uint8_t priv[56],pub[56],shared[56]; memset(priv,0x55,sizeof(priv)); memset(pub,0x66,sizeof(pub)); memset(shared,0x77,sizeof(shared)); reset(inject,short_at);
	int ret=vault_x448_shared(priv,pub,shared); assert(ret==(inject?PICOKEYS_EXEC_ERROR:short_at?PICOKEYS_WRONG_LENGTH:PICOKEYS_OK));
	assert(!reseeded && initialized==freed && initialized==(inject==1?0u:3u));
	check_value(priv,0x55); check_value(pub,0x66); check_value(shared,ret?0:0xab);
}
int main(void){
	for(unsigned i=0;i<=4;++i){ test_generate(i,0); }
	test_generate(0,3); test_generate(0,4);
	for(unsigned i=0;i<=10;++i){ test_shared(i,0); }
	test_shared(0,10);
	puts("Vault X448 entropy failure: 19 cases PASS");
	return 0;
}
