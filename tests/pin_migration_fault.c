#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { PICOKEYS_OK=0,PICOKEYS_EXEC_ERROR=-1,MAX_PIN_RETRIES=8 };
typedef struct { const uint8_t *data; size_t len; } const_byte_array_t;
#define CONST_BYTE_ARRAY(p,n) ((const_byte_array_t){p,n})
typedef struct { uint8_t data[61]; size_t len; } file_t;
static file_t key_file,pin_file,external_file;
static file_t *ef_keydev=&key_file,*ef_pin=&pin_file,*ef_keydev_enc=&external_file;
static uint8_t session_pin[32];
static bool keydev_unlocked;
static struct { unsigned permissions; } ppaut;
static unsigned calls,fault,commits,refreshes,persists,invalidations,stops;
static bool legacy_case;
static const uint8_t *file_get_data(file_t *f){ return f->len?f->data:NULL; }
static size_t file_get_size(file_t *f){ return f->len; }
static bool file_has_data(file_t *f){ return f->len!=0; }
static void mbedtls_platform_zeroize(void *p,size_t n){ memset(p,0,n); }
static void pin_derive_session(const_byte_array_t hash,uint8_t *out){ assert(hash.len==16); memset(out,0x22,32); }
static void hash_multi(const_byte_array_t hash,uint8_t *out){ assert(hash.len==16); memset(out,0x11,32); }
static void pin_derive_verifier(const_byte_array_t hash,uint8_t *out){ assert(hash.len==16); memset(out,0x33,32); }
static bool fail(void){ return ++calls==fault; }
static int keycore_rng_reseed(void){ return fail()?-1:0; }
static int load_keydev(uint8_t *out){ assert(session_pin[0]==(legacy_case?0x11:0x22)); memset(out,0x44,32); if(fail()){ return -1; } if(key_file.len==61 && key_file.data[0]==3){ keydev_unlocked=true; } return 0; }
static int keycore_prepare_pin_wrapped_key(const uint8_t *key,const uint8_t *session,uint8_t *out){ assert(key[0]==0x44 && session[0]==0x22); memset(out,0x55,61); out[0]=3; return fail()?-1:0; }
static int keycore_commit_pin_pair(const uint8_t *pin,const uint8_t *key){ assert(pin[0]==8 && pin[2]==1 && pin[3]==0x33 && key[0]==3); ++commits; if(fail()){ return -1; } memcpy(pin_file.data,pin,35); pin_file.len=35; memcpy(key_file.data,key,61); key_file.len=61; return 0; }
static bool persist_pin_retry_counter(file_t *f,const uint8_t *pin,size_t n){ assert(f==ef_pin && n==35 && pin[0]==8); ++persists; if(fail()){ return false; } memcpy(f->data,pin,n); return true; }
static void keycore_refresh_pin_token_views(void){ ++refreshes; }
static void stopUsingPinUvAuthToken(void){ ++stops; }
static void fido_object_authorization_session_invalidate(void){ ++invalidations; }
#include "../keycore/auth/entropy/pin_migration.inc"

static void test(bool legacy,size_t key_size,uint8_t format,bool external,unsigned inject){
	legacy_case=legacy; fault=inject; calls=commits=refreshes=persists=invalidations=stops=0;
	memset(&pin_file,0,sizeof(pin_file)); pin_file.len=legacy?34:35; pin_file.data[0]=7; pin_file.data[2]=legacy?0x66:1;
	memset(&key_file,0,sizeof(key_file)); key_file.len=key_size; key_file.data[0]=format;
	external_file.len=external?32:0; memset(session_pin,0xaa,sizeof(session_pin)); keydev_unlocked=false; ppaut.permissions=1;
	file_t old_pin=pin_file,old_key=key_file;
	uint8_t pin[35]={0},hash[16]={0}; memcpy(pin,pin_file.data,pin_file.len);
	bool fast=!legacy && ((key_size==61 && format==3)||external);
	bool reject=legacy&&external;
	int ret=keycore_finish_verified_pin(pin,legacy,hash);
	assert((ret==0)==(!inject&&!reject));
	if(ret!=0){ assert(!memcmp(&pin_file,&old_pin,sizeof(pin_file)) && !memcmp(&key_file,&old_key,sizeof(key_file))); assert(!keydev_unlocked && !ppaut.permissions && stops==1 && invalidations==1 && !refreshes); for(size_t i=0;i<32;++i){ assert(!session_pin[i]); } }
	else{ assert(session_pin[0]==0x22 && pin_file.data[0]==8); if(fast){ assert(persists==1 && commits==0 && refreshes==0); if(!external){ assert(keydev_unlocked); } }else{ assert(commits==1 && refreshes==1 && !persists && key_file.data[0]==3 && pin_file.len==35); } }
}
int main(void){
	for(unsigned i=0;i<=4;++i){ test(true,61,2,false,i); test(false,61,2,false,i); test(false,33,1,false,i); test(true,32,0,false,i); }
	for(unsigned i=0;i<=2;++i){ test(false,61,3,false,i); }
	for(unsigned i=0;i<=1;++i){ test(false,0,0,true,i); }
	test(true,0,0,true,0);
	puts("PIN migration: 26 cases PASS");
	return 0;
}
