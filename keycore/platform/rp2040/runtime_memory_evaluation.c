#include "runtime_memory_metrics.h"
#include "runtime_heap_control.h"
#include <errno.h>
#include <malloc.h>
#include "pico/mutex.h"
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "hardware/structs/mpu.h"
#include "pico/multicore.h"

#if !defined(PICO_RP2040) || !PICO_RP2040
#error Runtime memory evaluation requires RP2040
#endif
extern char __StackBottom, __StackTop, __StackOneBottom, __StackOneTop, __end__, __HeapLimit;
// デバッガーで停止状態の数値だけを取得する。通信APIや秘密のダンプを追加しない。
volatile keycore_runtime_memory_t keycore_runtime_memory={.version=3};
static uint32_t last_core0_sample;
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
// 回復処理を確認した呼出し元だけが利用できる。その他のcallocはSDKのpanicを維持する。
extern void* __real_calloc(size_t count,size_t size);
void* keycore_runtime_try_calloc(size_t count,size_t size){
	if(__get_current_exception()){ return NULL; }
	recursive_mutex_enter_blocking(&keycore_newlib_mutex);
	volatile keycore_heap_metrics_t* m=&keycore_runtime_memory.heap;
	keycore_memory_increment(&m->try_requests);
	void* result=NULL;
	if(!size || count<=SIZE_MAX/size){ result=__real_calloc(count,size); }
	if(!result){ keycore_memory_increment(&m->try_failed); errno=ENOMEM; }
	recursive_mutex_exit(&keycore_newlib_mutex);
	return result;
}
// メタデータの走査を同じmutexで保護する。走査時間と実機負荷は評価対象とする。
static void observe_heap(void){
	if(__get_current_exception()){ return; }
	recursive_mutex_enter_blocking(&keycore_newlib_mutex);
	const struct mallinfo info=mallinfo();
	const uintptr_t start=(uintptr_t)&__end__, end=(uintptr_t)&__HeapLimit;
	if(end>=start){ keycore_heap_sample_allocation(&keycore_runtime_memory.heap,(uint32_t)(end-start),info.arena,info.uordblks,info.fordblks,info.ordblks); }
	else{ keycore_runtime_memory.heap.allocation_invalid=1; }
	recursive_mutex_exit(&keycore_newlib_mutex);
}
// スタックの書込み・走査中は現在コアの割込みを停止する。別コアの領域は操作しない。
static void observe_stack(int begin){
	const unsigned core=get_core_num();
	if(core>1){ return; }
	const uintptr_t bottom=(uintptr_t)(core?&__StackOneBottom:&__StackBottom);
	const uintptr_t top=(uintptr_t)(core?&__StackOneTop:&__StackTop);
	volatile keycore_stack_metrics_t* m=&keycore_runtime_memory.stack[core];
	const uint32_t irq=save_and_disable_interrupts();
	uintptr_t sp; uint32_t exception;
	__asm volatile("mov %0, sp\n\tmrs %1, ipsr":"=r"(sp),"=r"(exception)::"memory");
	// 既知の配置とスレッドモードだけを対象とする。MPUが有効なら保護を解除せず計測を拒否する。
	if(exception || mpu_hw->ctrl || (core==0 && (bottom!=0x20040000u || top!=0x20042000u)) || (core==1 && (bottom!=0x2003c000u || top!=0x20040000u)) || sp<bottom || sp>top || (sp&3u)){
		m->invalid=1;
	}else{
		const uint32_t words=(uint32_t)((top-bottom)/4);
		uint32_t free_words=(uint32_t)((sp-bottom)/4);
		if(begin){
			// 追加の64Bは触らない。インラインのマーカー処理は呼出しを行わない。
			if(free_words>16){ free_words-=16; }else{ free_words=0; }
			keycore_stack_begin(m,(volatile uint32_t*)bottom,words,free_words);
		}else{ keycore_stack_sample(m,(const volatile uint32_t*)bottom,words,free_words); }
	}
	restore_interrupts(irq);
}
void keycore_runtime_memory_begin(void){ observe_stack(1); }
void keycore_runtime_memory_sample(void){
	if(get_core_num()==0){
		const uint32_t now=time_us_32();
		if(now-last_core0_sample<1000000u){ return; }
		last_core0_sample=now;
	}
	observe_stack(0);
	observe_heap();
}
// Newlib内部の直接拡張も直列化する。評価構成専用にSDKのOS1予約ロックを使用する。
extern void* __real__sbrk(int incr);
void* __wrap__sbrk(int incr){
	uint32_t exception;
	__asm volatile("mrs %0, ipsr":"=r"(exception)::"memory");
	// IRQ/NMIからはロックを待たず拒否する。malloc全体のIRQ安全性を意味しない。
	if(exception){ return (void*)-1; }
	spin_lock_t* lock=spin_lock_instance(PICO_SPINLOCK_ID_OS1);
	const uint32_t irq=spin_lock_blocking(lock);
	void* result=keycore_heap_extend(&keycore_runtime_memory.heap,(uintptr_t)&__end__,(uintptr_t)&__HeapLimit,KEYCORE_RUNTIME_HEAP_BUDGET_BYTES,incr,__real__sbrk);
	spin_unlock(lock,irq);
	if(result==(void*)-1){ errno=ENOMEM; }
	return result;
}
