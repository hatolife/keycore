#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { PICOKEYS_EXEC_ERROR=-1, MBEDTLS_X509_CRT_VERSION_3=2, MBEDTLS_PK_ECKEY=1, MBEDTLS_MD_SHA256=2, MBEDTLS_X509_KU_DIGITAL_SIGNATURE=0x80, MBEDTLS_X509_KU_KEY_CERT_SIGN=4 };
typedef struct { uint8_t value; } mbedtls_ecdsa_context;
typedef struct { mbedtls_ecdsa_context ec; } mbedtls_pk_context;
typedef struct { int unused; } mbedtls_x509write_cert;
typedef struct { uint8_t *data; size_t len; } byte_array_t;
#define BYTE_ARRAY(p,n) ((byte_array_t){p,n})
#define mbedtls_pk_ec(k) (&(k).ec)
static unsigned step,fault,init,freed,invalid_length;
static int result(void){ return ++step==fault ? -1 : 0; }
static void mbedtls_platform_zeroize(void *p,size_t n){ memset(p,0,n); }
static int keycore_rng_reseed(void){ return result(); }
static int keycore_rng_available(void){ return result(); }
static void mbedtls_x509write_crt_init(mbedtls_x509write_cert *c){ memset(c,0,sizeof(*c)); ++init; }
static void mbedtls_pk_init(mbedtls_pk_context *k){ memset(k,0,sizeof(*k)); ++init; }
static void mbedtls_x509write_crt_free(mbedtls_x509write_cert *c){ (void)c; ++freed; }
static void mbedtls_pk_free(mbedtls_pk_context *k){ memset(k,0,sizeof(*k)); ++freed; }
static void mbedtls_x509write_crt_set_version(mbedtls_x509write_cert *c,int v){ (void)c; (void)v; }
static int mbedtls_pk_info_from_type(int type){ return type; }
static int mbedtls_pk_setup(mbedtls_pk_context *k,int type){ (void)k; (void)type; return result(); }
static int mbedtls_ecdsa_from_keypair(mbedtls_ecdsa_context *out,const mbedtls_ecdsa_context *in){ assert(out!=in); *out=*in; return result(); }
static int mbedtls_x509write_crt_set_validity(mbedtls_x509write_cert *c,const char *a,const char *b){ (void)c; (void)a; (void)b; return result(); }
static int mbedtls_x509write_crt_set_issuer_name(mbedtls_x509write_cert *c,const char *s){ (void)c; (void)s; return result(); }
static int mbedtls_x509write_crt_set_subject_name(mbedtls_x509write_cert *c,const char *s){ (void)c; (void)s; return result(); }
static int random_fill_buffer(byte_array_t b){ memset(b.data,0xa5,b.len); return result(); }
static int mbedtls_x509write_crt_set_serial_raw(mbedtls_x509write_cert *c,const uint8_t *p,size_t n){ (void)c; assert(n==16 && p[0]==0xa5); return result(); }
static void mbedtls_x509write_crt_set_subject_key(mbedtls_x509write_cert *c,mbedtls_pk_context *k){ (void)c; assert(k->ec.value==0x67); }
static void mbedtls_x509write_crt_set_issuer_key(mbedtls_x509write_cert *c,mbedtls_pk_context *k){ (void)c; assert(k->ec.value==0x67); }
static void mbedtls_x509write_crt_set_md_alg(mbedtls_x509write_cert *c,int alg){ (void)c; (void)alg; }
static int mbedtls_x509write_crt_set_basic_constraints(mbedtls_x509write_cert *c,int ca,int len){ (void)c; (void)ca; (void)len; return result(); }
static int mbedtls_x509write_crt_set_subject_key_identifier(mbedtls_x509write_cert *c){ (void)c; return result(); }
static int mbedtls_x509write_crt_set_authority_key_identifier(mbedtls_x509write_cert *c){ (void)c; return result(); }
static int mbedtls_x509write_crt_set_key_usage(mbedtls_x509write_cert *c,unsigned usage){ (void)c; (void)usage; return result(); }
static int random_fill_iterator(void *p,unsigned char *out,size_t n){ (void)p; memset(out,0x71,n); return 0; }
static int mbedtls_x509write_crt_der(mbedtls_x509write_cert *c,uint8_t *out,size_t n,int (*rng)(void *,unsigned char *,size_t),void *p){ (void)c; assert(rng(p,out,n)==0); if(result()!=0){ return -1; } if(invalid_length==1){ return 0; } if(invalid_length==2){ return (int)n+1; } return (int)n; }
#include "cert_entropy_under_test.inc"

static void test(unsigned inject,unsigned length){
	step=init=freed=0; fault=inject; invalid_length=length;
	mbedtls_ecdsa_context key={0x67}; uint8_t output[64]; memset(output,0x55,sizeof(output));
	const int ret=x509_create_cert(&key,output,sizeof(output));
	assert(key.value==0x67 && init==freed && init==(inject==1?0u:2u));
	assert(ret==(inject||length?PICOKEYS_EXEC_ERROR:(int)sizeof(output)));
	assert(step==(inject?inject:length?13u:14u));
	for(size_t i=0;i<sizeof(output);++i){ assert(output[i]==(ret<0?0:0x71)); }
}
int main(void){
	for(unsigned i=0;i<=14;++i){ test(i,0); }
	test(0,1); test(0,2);
	puts("Self-signed certificate entropy failure: 17 cases PASS");
	return 0;
}
