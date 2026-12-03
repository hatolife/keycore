#include <pin_secret_cleanup.h>
extern void fill_pin(uint8_t*, unsigned);
// ARM最適化済みオブジェクトでスコープ終了時の消去呼出しを検査する。
__attribute__((noinline,used)) void pin_scope_probe(void){
	uint8_t key[32] KEYCORE_PIN_WIPE(32);
	fill_pin(key,sizeof(key));
}
