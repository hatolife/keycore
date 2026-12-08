#include "runtime_memory_metrics.h"
#include "runtime_heap_control.h"
#include <errno.h>
#include "pico/stdlib.h"
#include "hardware/sync.h"
#include "hardware/structs/mpu.h"
#include "pico/multicore.h"

#if !defined(PICO_RP2040) || !PICO_RP2040
#error Runtime memory evaluation requires RP2040
#endif
extern char __StackBottom, __StackTop, __StackOneBottom, __StackOneTop, __end__, __HeapLimit;
// デバッガーで停止状態の数値だけを取得する。通信APIや秘密のダンプを追加しない。
volatile keycore_runtime_memory_t keycore_runtime_memory={.version=2};
static uint32_t last_core0_sample;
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
