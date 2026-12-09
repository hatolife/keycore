#include "pico/mutex.h"
#include "pico/stdlib.h"
#include "hardware/sync.h"

#if !defined(PICO_RP2040) || !PICO_RP2040
#error Runtime Newlib lock requires RP2040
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
