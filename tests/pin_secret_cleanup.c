#include <pin_secret_cleanup.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){ fprintf(stderr,"%d: %s\n",__LINE__,#x); exit(1); } }while(0)
KEYCORE_PIN_WIPE_SIZE(padded, 256 + 16)
static unsigned calls[4];
void __real_mbedtls_platform_zeroize(void*, size_t);
// 消去の直後でまだ有効なバッファを確認する。寿命終了後はアクセスしない。
void __wrap_mbedtls_platform_zeroize(void* p,size_t n){
	uint8_t* bytes=p;
	switch(n){
	case 32: ++calls[0]; break;
	case 35: ++calls[1]; break;
	case 64: ++calls[2]; break;
	case 272: ++calls[3]; break;
	default: CHECK(0);
	}
	for(size_t i=0;i<n;++i){ CHECK(bytes[i]==0xa5); }
	__real_mbedtls_platform_zeroize(p,n);
	for(size_t i=0;i<n;++i){ CHECK(bytes[i]==0); }
}
__attribute__((noinline)) int exercise_pin_cleanup(int exit_mode){
	if(exit_mode==0){ return 0; }
	{
		uint8_t key[32] KEYCORE_PIN_WIPE(32), pin[35] KEYCORE_PIN_WIPE(35);
		uint8_t shared[64] KEYCORE_PIN_WIPE(64), padded[256 + 16] KEYCORE_PIN_WIPE(padded);
		memset(key,0xa5,sizeof(key)); memset(pin,0xa5,sizeof(pin)); memset(shared,0xa5,sizeof(shared)); memset(padded,0xa5,sizeof(padded));
		if(exit_mode==1){ return 1; }
		if(exit_mode==2){ goto out; }
	}
out:
	return 0;
}
int main(void){
	CHECK(exercise_pin_cleanup(0)==0);
	for(size_t i=0;i<4;++i){ CHECK(calls[i]==0); }
	CHECK(exercise_pin_cleanup(1)==1);
	CHECK(exercise_pin_cleanup(2)==0);
	CHECK(exercise_pin_cleanup(3)==0);
	for(size_t i=0;i<4;++i){ CHECK(calls[i]==3); }
	puts("PIN secret cleanup tests PASS"); return 0;
}
