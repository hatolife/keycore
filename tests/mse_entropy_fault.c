#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

enum { CborNoError=0, CTAP2_ERR_PROCESSING=0x21, CTAP1_ERR_INVALID_PARAMETER=2, MBEDTLS_ECP_MAX_BYTES=66, MBEDTLS_ECP_DP_SECP256R1=1, MBEDTLS_ECP_PF_UNCOMPRESSED=2, MBEDTLS_MD_SHA256=3 };
typedef int CborError;
typedef struct { uint8_t *data; size_t len; } CborByteString;
typedef struct { int unused; } CborEncoder;
typedef struct { int X,Y,Z; } Point;
typedef struct { struct { struct { int grp,d; Point Q,Qp; } mbed_ecdh; } ctx; } mbedtls_ecdh_context;
static struct { uint8_t Qpt[65],key_enc[44]; bool init; } mse;
static unsigned step,fault,short_at,allocated,freed;
static int result(void){ assert(!mse.init); return ++step==fault?-1:0; }
static void mbedtls_platform_zeroize(void *p,size_t n){ memset(p,0,n); }
static int keycore_rng_reseed(void){ return result(); }
static int keycore_rng_available(void){ return result(); }
static void mbedtls_ecdh_init(mbedtls_ecdh_context *c){ memset(c,0,sizeof(*c)); ++allocated; }
static void mbedtls_ecdh_free(mbedtls_ecdh_context *c){ (void)c; ++freed; }
static int mbedtls_ecdh_setup(mbedtls_ecdh_context *c,int g){ (void)c; (void)g; return result(); }
typedef int (*Rng)(void *,unsigned char *,size_t);
static int random_fill_iterator(void *p,unsigned char *out,size_t n){ (void)p; memset(out,0xab,n); return result(); }
static int mbedtls_ecdh_gen_public(int *g,int *d,Point *q,Rng rng,void *p){ (void)g; (void)d; (void)q; uint8_t tmp[32]; return rng(p,tmp,sizeof(tmp)); }
static int mbedtls_mpi_lset(int *p,int v){ (void)p; (void)v; return result(); }
static int mbedtls_mpi_read_binary(int *p,const uint8_t *v,size_t n){ (void)p; (void)v; (void)n; return result(); }
static int mbedtls_ecp_point_write_binary(int *g,Point *q,int f,size_t *olen,uint8_t *out,size_t n){ (void)g; (void)q; (void)f; memset(out,0x31,n); *olen=n-(short_at==7); return result(); }
static int mbedtls_ecdh_calc_secret(mbedtls_ecdh_context *c,size_t *olen,uint8_t *out,size_t n,Rng rng,void *p){ (void)c; *olen=32-(short_at==8); return rng(p,out,n); }
static int mbedtls_md_info_from_type(int v){ return v; }
static int mbedtls_hkdf(int md,const uint8_t *salt,size_t sn,const uint8_t *in,size_t n,const uint8_t *info,size_t ilen,uint8_t *out,size_t olen){ (void)md; (void)salt; (void)sn; (void)in; (void)n; (void)info; (void)ilen; memset(out,0x72,olen); return result(); }
static int cbor_encoder_create_map(CborEncoder *a,CborEncoder *b,size_t n){ (void)a; (void)b; (void)n; return result(); }
static int cbor_encode_uint(CborEncoder *a,unsigned v){ (void)a; (void)v; return result(); }
static int COSE_key_shared(mbedtls_ecdh_context *c,CborEncoder *a,CborEncoder *b){ (void)c; (void)a; (void)b; return result(); }
static int cbor_encoder_close_container(CborEncoder *a,CborEncoder *b){ (void)a; (void)b; return result(); }
#include "mse_entropy_under_test.inc"

static void test(unsigned inject,unsigned invalid_length){
	uint8_t key[32]={0}; CborByteString input={key,sizeof(key)}; CborEncoder a,b,c;
	memset(mse.Qpt,0xff,sizeof(mse.Qpt)); memset(mse.key_enc,0xff,sizeof(mse.key_enc)); mse.init=true;
	step=allocated=freed=0; fault=inject; short_at=invalid_length;
	const int ret=mse_agree(&input,&input,&a,&b,&c);
	assert((ret==0)==(!inject && !invalid_length)); assert(mse.init==(ret==0));
	assert(allocated==freed && allocated==(inject==1?0u:1u));
	for(size_t i=0;i<sizeof(mse.Qpt);++i){ assert(mse.Qpt[i]==(ret?0:0x31)); }
	for(size_t i=0;i<sizeof(mse.key_enc);++i){ assert(mse.key_enc[i]==(ret?0:0x72)); }
}
int main(void){
	for(unsigned i=0;i<=14;++i){ test(i,0); }
	test(0,7); test(0,8);
	puts("MSE entropy failure: 17 cases PASS");
	return 0;
}
