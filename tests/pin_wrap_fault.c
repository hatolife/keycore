#include "picokeys.h"
#include "fido.h"
#include "files.h"
#include "crypto_utils.h"
#include "serial.h"
#include "mbedtls/platform_util.h"
#include <assert.h>
#include <stdio.h>

static file_t storage;
file_t *ef_keydev = &storage;
uint8_t pico_serial_hash[32];
static unsigned fail_at, aes_calls, wrap_calls, write_calls, commits;
static uint8_t stored[61];

// 暗号ライブラリの代替ではなく、実ステージ関数の障害伝播と保存順序を検査する模擬処理。
void derive_kbase(uint8_t base[32]){ memset(base, 0x45, 32); }
int aes_encrypt(const_byte_array_t key,const uint8_t *iv,int mode,byte_array_t data){
	assert(key.len==32 && key.data[0]==0x45 && iv==pico_serial_hash && mode==PICOKEYS_AES_MODE_CBC && data.len==32);
	++aes_calls;
	if(fail_at==1){ return PICOKEYS_EXEC_ERROR; }
	for(size_t i=0;i<data.len;++i){ data.data[i]^=0x45; }
	return PICOKEYS_OK;
}
int encrypt_with_aad(const uint8_t key[32],const_byte_array_t input,pin_kdf_version_t version,uint8_t *out){
	assert(key[0]==0x67 && input.len==32 && input.data[0]==(0x12^0x45) && version==PIN_KDF_V2);
	++wrap_calls;
	memset(out,0x89,60);
	if(fail_at==2){ return PICOKEYS_EXEC_ERROR; }
	return PICOKEYS_OK;
}
int file_put_data(file_t *file,const_byte_array_t data){
	assert(file==ef_keydev && data.len==sizeof(stored) && data.data[0]==0x03 && data.data[1]==0x89 && aes_calls==1 && wrap_calls==1);
	++write_calls;
	if(fail_at==3){ return PICOKEYS_EXEC_ERROR; }
	memcpy(stored,data.data,data.len);
	return PICOKEYS_OK;
}
void flash_commit(void){ assert(write_calls==1 && fail_at==0); ++commits; }

static void test(unsigned failure){
	uint8_t keydev[32],pin_token[32];
	memset(keydev,0x12,sizeof(keydev));
	memset(pin_token,0x67,sizeof(pin_token));
	memset(stored,0xa5,sizeof(stored));
	fail_at=failure;
	aes_calls=wrap_calls=write_calls=commits=0;
	keydev_unlocked=false;
	int ret=keycore_store_pin_wrapped_key(keydev,pin_token);
	assert(aes_calls==1);
	assert(wrap_calls==(failure!=1));
	assert(write_calls==(failure==0 || failure==3));
	assert(commits==(failure==0));
	assert(keydev_unlocked==(failure==0));
	assert((ret==PICOKEYS_OK)==(failure==0));
	assert(stored[0]==(failure==0 ? 0x03 : 0xa5));
	for(size_t i=1;i<sizeof(stored);++i){ assert(stored[i]==(failure==0 ? 0x89 : 0xa5)); }
	for(size_t i=0;i<sizeof(keydev);++i){ assert(keydev[i]==0x12 && pin_token[i]==0x67); }
}
int main(void){
	for(unsigned i=0;i<4;++i){ test(i); }
	puts("PIN wrap persistence boundary PASS");
	return 0;
}
