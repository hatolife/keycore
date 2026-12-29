#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include "pico/mutex.h"
#include "pico/stdlib.h"
#include "hardware/sync.h"

#if !PICO_RP2040 && !(PICO_RP2350 && (KEYCORE_PICO2_EVALUATION || KEYCORE_FG16_EVALUATION))
#error Runtime Newlib lock requires RP2040 or the RP2350 evaluation
#endif
// Newlibの内部割当も保護する。SDKの公開mallocラッパーの既定mutexとpanicは維持する。
auto_init_recursive_mutex(keycore_newlib_mutex);
struct _reent;
void __wrap___malloc_lock(struct _reent* reent){
	(void)reent;
	if(__get_current_exception()){ panic("Newlib allocation in exception context"); }
	recursive_mutex_enter_blocking(&keycore_newlib_mutex);
}
void __wrap___malloc_unlock(struct _reent* reent){
	(void)reent;
	recursive_mutex_exit(&keycore_newlib_mutex);
}
// 失敗から復帰できることを確認した箇所だけがSDKのpanicを経ない割当を使う。
// 他の呼出し元とSDK全体の保護動作は変更しない。
extern void* __real_calloc(size_t count,size_t size);
void* keycore_runtime_try_calloc(size_t count,size_t size){
	if(__get_current_exception()){ return NULL; }
	if(size && count>SIZE_MAX/size){ errno=ENOMEM; return NULL; }
	__wrap___malloc_lock(NULL);
	void* result=__real_calloc(count,size);
	__wrap___malloc_unlock(NULL);
	if(!result){ errno=ENOMEM; }
	return result;
}
