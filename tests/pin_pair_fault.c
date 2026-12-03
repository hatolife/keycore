#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// RAMキャッシュと永続データを分け、実ジャーナル処理に障害を注入する。
enum { PICOKEYS_OK=0,PICOKEYS_EXEC_ERROR=-1,SPECIFY_EF=1,MAX_PIN_RETRIES=8,MBEDTLS_MD_SHA256=1 };
enum { EF_PIN,EF_KEY_DEV,EF_KEYCORE_PIN_PAIR,FILE_COUNT };
typedef struct { const uint8_t *data; size_t len; } const_byte_array_t;
#define CONST_BYTE_ARRAY(p,n) ((const_byte_array_t){p,n})
typedef struct { uint8_t *data; size_t len; uint8_t bytes[132]; } file_t;
static file_t files[FILE_COUNT],durable[FILE_COUNT];
static bool keydev_unlocked,has_keydev_dec;
static uint8_t keydev_dec[32],session_pin[32];
static unsigned step,fail_at,invalidations;
static bool fault(void){ return ++step==fail_at; }
static void copy_file(file_t *dst,const file_t *src){ memcpy(dst->bytes,src->bytes,sizeof(dst->bytes)); dst->len=src->len; dst->data=src->data ? dst->bytes : NULL; }
static void mbedtls_platform_zeroize(void *p,size_t n){ memset(p,0,n); }
static int mbedtls_ct_memcmp(const void *a,const void *b,size_t n){ return memcmp(a,b,n); }
static void derive_kbase(uint8_t base[32]){ memset(base,0x12,32); }
static int mbedtls_md_info_from_type(int t){ return t; }
// 暗号の強度ではなく、タグ検査とエラー伝播の呼出し境界を検証する。
static int mbedtls_md_hmac(int md,const uint8_t *key,size_t kn,const uint8_t *data,size_t n,uint8_t *tag){
	assert(md==MBEDTLS_MD_SHA256 && kn==32);
	memcpy(tag,key,32);
	for(size_t i=0;i<n;++i){ tag[i%32]=(uint8_t)(tag[i%32]*31u+data[i]); }
	return 0;
}
static void fido_object_authorization_session_invalidate(void){ ++invalidations; }
static file_t *file_search_by_fid(uint16_t fid,const file_t *parent,int mode){ assert(!parent && mode==SPECIFY_EF && fid<FILE_COUNT); return &files[fid]; }
static size_t file_get_size(const file_t *f){ return f->len; }
static uint8_t *file_get_data(const file_t *f){ return f->data; }
static int file_put_data(file_t *f,const_byte_array_t b){ if(fault()){ return -1; } assert(b.len<=sizeof(f->bytes)); memcpy(f->bytes,b.data,b.len); f->len=b.len; f->data=f->bytes; return 0; }
static bool flash_commit_sync(unsigned ms){ assert(ms==500); if(fault()){ return false; } for(unsigned i=0;i<FILE_COUNT;++i){ copy_file(&durable[i],&files[i]); } return true; }
static int flash_clear_file(file_t *f){ if(fault()){ return -1; } memset(f,0,sizeof(*f)); return 0; }
static void file_scan_flash(void){ for(unsigned i=0;i<FILE_COUNT;++i){ copy_file(&files[i],&durable[i]); } }
#include "../keycore/auth/entropy/pin_pair.inc"

static uint8_t old_pin[35],old_key[61],new_pin[35],new_key[61];
static void set_record(file_t *f,const uint8_t *p,size_t n){ memcpy(f->bytes,p,n); f->len=n; f->data=f->bytes; }
static void start(void){
	memset(files,0,sizeof(files)); memset(durable,0,sizeof(durable));
	memset(old_pin,0x11,sizeof(old_pin)); old_pin[0]=7; old_pin[2]=1;
	memset(old_key,0x22,sizeof(old_key)); old_key[0]=3;
	memset(new_pin,0x33,sizeof(new_pin)); new_pin[0]=8; new_pin[2]=1;
	memset(new_key,0x44,sizeof(new_key)); new_key[0]=3;
	set_record(&durable[EF_PIN],old_pin,sizeof(old_pin)); set_record(&durable[EF_KEY_DEV],old_key,sizeof(old_key));
	file_scan_flash(); step=fail_at=invalidations=0; keycore_pin_pair_fault=keycore_pin_pair_ready=false;
	assert(!keycore_pin_storage_available() && keycore_recover_pin_pair()==0);
}
static void verify_pair(bool newer){
	assert(pin_pair_equal(&files[EF_PIN],newer?new_pin:old_pin,sizeof(old_pin)));
	assert(pin_pair_equal(&files[EF_KEY_DEV],newer?new_key:old_key,sizeof(old_key)));
	assert(!files[EF_KEYCORE_PIN_PAIR].data);
}
static void reboot(void){ file_scan_flash(); keycore_pin_pair_fault=keycore_pin_pair_ready=false; step=fail_at=0; }
static void test_cut(unsigned at){
	start(); fail_at=at;
	int ret=keycore_commit_pin_pair(new_pin,new_key);
	if(at){ assert(ret!=0 && !keycore_pin_storage_available() && invalidations==1); assert(keycore_recover_pin_pair()!=0); }
	else{ assert(ret==0 && keycore_pin_storage_available()); }
	reboot(); assert(keycore_recover_pin_pair()==0); verify_pair(!at || at>=3);
	// 正常終了後のPIN試行回数を再起動で巻き戻さない。
	if(!at || at>=3){ files[EF_PIN].bytes[0]=7; assert(flash_commit_sync(500)); reboot(); assert(keycore_recover_pin_pair()==0 && files[EF_PIN].bytes[0]==7); }
}
static void test_corrupt(void){
	start(); fail_at=3; assert(keycore_commit_pin_pair(new_pin,new_key)!=0); reboot();
	files[EF_KEYCORE_PIN_PAIR].bytes[50]^=1;
	assert(keycore_recover_pin_pair()!=0 && !keycore_pin_storage_available() && step==0);
	assert(pin_pair_equal(&files[EF_PIN],old_pin,sizeof(old_pin)) && pin_pair_equal(&files[EF_KEY_DEV],old_key,sizeof(old_key)));
}
static void test_recovery_cut(unsigned at){
	start(); fail_at=3; assert(keycore_commit_pin_pair(new_pin,new_key)!=0); reboot(); fail_at=at;
	assert(keycore_recover_pin_pair()!=0 && !keycore_pin_storage_available());
	reboot(); assert(keycore_recover_pin_pair()==0); verify_pair(true);
}
int main(void){
	for(unsigned i=0;i<=8;++i){ test_cut(i); }
	for(unsigned i=1;i<=6;++i){ test_recovery_cut(i); }
	test_corrupt();
	puts("PIN pair journal: 16 cases PASS");
	return 0;
}
