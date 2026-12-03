#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// 実Reset実装を、乱数・暗号・Flashの境界だけ模擬して試験する。
enum { PICOKEYS_OK=0, PICOKEYS_EXEC_ERROR=-1, MBEDTLS_ECP_DP_SECP256R1=1, PICOKEYS_AES_MODE_CBC=1, SPECIFY_EF=1 };
enum { EF_KEY_DEV,EF_EE_DEV,EF_AUTHTOKEN,EF_PAUTHTOKEN,EF_DEV_STATE,EF_COUNTER,EF_LARGEBLOB,EF_PIN,EF_KEY_DEV_ENC,FILE_COUNT };
typedef struct { uint8_t *data; size_t len; } byte_array_t;
typedef struct { const uint8_t *data; size_t len; } const_byte_array_t;
#define BYTE_ARRAY(p,n) ((byte_array_t){p,n})
#define CONST_BYTE_ARRAY(p,n) ((const_byte_array_t){p,n})
typedef struct { int dummy; } mbedtls_ecdsa_context;
typedef struct { uint8_t bytes[2048]; size_t len; } file_t;
static file_t files[FILE_COUNT];
static bool fido_init_ok,keydev_unlocked,has_keydev_dec,needs_power_cycle;
static uint8_t keydev_dec[32],session_pin[32],paut[64],ppaut[64],certdev_sha256[32],pico_serial_hash[32];
static unsigned fault,step,erases,writes,syncs,clears,scans,init_checks;
static void mbedtls_platform_zeroize(void *p,size_t n){ memset(p,0,n); }
static int mbedtls_ct_memcmp(const void *a,const void *b,size_t n){ return memcmp(a,b,n); }
static int check_prepare(void){ assert(erases==0 && writes==0 && clears==0); return ++step==fault ? -1 : 0; }
static int keycore_rng_reseed(void){ return check_prepare(); }
static int keycore_rng_available(void){ return check_prepare(); }
static int random_fill_iterator(void *ctx,unsigned char *out,size_t n){ (void)ctx; memset(out,0x12,n); return check_prepare(); }
static int random_fill_buffer(byte_array_t b){ return random_fill_iterator(NULL,b.data,b.len); }
static void mbedtls_ecdsa_init(mbedtls_ecdsa_context *ctx){ ctx->dummy=0; }
static void mbedtls_ecdsa_free(mbedtls_ecdsa_context *ctx){ ctx->dummy=0; }
static int mbedtls_ecdsa_genkey(mbedtls_ecdsa_context *ctx,int curve,int (*rng)(void *,unsigned char *,size_t),void *arg){ (void)ctx; assert(curve==MBEDTLS_ECP_DP_SECP256R1); uint8_t out[32]; return rng(arg,out,sizeof(out)); }
static int mbedtls_ecp_write_key_ext(mbedtls_ecdsa_context *ctx,size_t *size,uint8_t *out,size_t n){ (void)ctx; memset(out,0x34,n); *size=n; return check_prepare(); }
static int x509_create_cert(mbedtls_ecdsa_context *ctx,uint8_t *out,size_t n){ (void)ctx; if(check_prepare()!=0){ return -1; } memset(out+n-64,0x56,64); return 64; }
static void derive_kbase(uint8_t *base){ memset(base,0x78,32); }
static int aes_encrypt(const_byte_array_t key,const uint8_t *iv,int mode,byte_array_t data){ assert(key.len==32 && iv==pico_serial_hash && mode==PICOKEYS_AES_MODE_CBC); memset(data.data,0x9a,data.len); return check_prepare(); }
static file_t *file_search_by_fid(uint16_t id,const file_t *parent,int mode){ assert(!parent && mode==SPECIFY_EF && id<FILE_COUNT); return &files[id]; }
static bool file_has_data(const file_t *f){ return f && f->len!=0; }
static size_t file_get_size(const file_t *f){ return f->len; }
static uint8_t *file_get_data(file_t *f){ return f->len ? f->bytes : NULL; }
static void keycore_reset_pin_state(void){ assert(step==9); ++clears; }
static void fido_object_authorization_session_invalidate(void){ assert(clears==1); }
static void file_initialize_flash(bool hard){ assert(hard && step==9 && clears==1 && !fido_init_ok); ++erases; memset(files,0,sizeof(files)); }
static bool flash_commit_sync(uint32_t timeout){ assert(erases==1 && timeout==500); ++syncs; return fault!=9+syncs; }
static void file_scan_flash(void){ ++scans; }
static int file_put_data(file_t *f,const_byte_array_t b){ assert(erases==1 && syncs==1 && scans==1 && step==9 && !f->len); ++writes; if(fault==11+writes){ return -1; } memcpy(f->bytes,b.data,b.len); f->len=b.len; return 0; }
static int scan_files_fido_checked(bool allow_generation){ assert(!allow_generation && writes==7 && scans==2 && syncs==2); ++init_checks; return fault==19 ? -1 : 0; }
#include "../keycore/auth/entropy/reset_fido.inc"

static void test(unsigned inject){
	fault=inject; step=erases=writes=syncs=clears=scans=init_checks=0;
	fido_init_ok=keydev_unlocked=has_keydev_dec=needs_power_cycle=true;
	memset(files,0,sizeof(files)); files[EF_PIN].bytes[0]=0xa5; files[EF_PIN].len=1;
	int ret=keycore_reset_fido();
	assert((ret==0)==(inject==0));
	if(inject>=1 && inject<=9){ assert(erases==0 && writes==0 && clears==0 && fido_init_ok && files[EF_PIN].len==1 && files[EF_PIN].bytes[0]==0xa5); }
	else if(inject){ assert(erases==1 && !fido_init_ok); }
	else{ assert(erases==1 && writes==7 && init_checks==1 && fido_init_ok && !needs_power_cycle && !files[EF_PIN].len); assert(files[EF_KEY_DEV].bytes[0]==1 && files[EF_KEY_DEV].bytes[1]==0x9a && files[EF_EE_DEV].bytes[0]==0x56 && files[EF_AUTHTOKEN].bytes[0]==0x12); }
}
int main(void){
	for(unsigned i=0;i<=19;++i){ test(i); }
	puts("Reset entropy preparation/commit boundaries: 20 cases PASS");
	return 0;
}
