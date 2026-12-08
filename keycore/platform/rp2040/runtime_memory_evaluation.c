#include "runtime_memory_metrics.h"
#include "runtime_heap_budget.h"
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
// 固定SDKのmalloc mutexによる既存の直列化を維持する。直接の並行_sbrkは対象外とする。
extern void* __real__sbrk(int incr);
void* __wrap__sbrk(int incr){
	const uintptr_t start=(uintptr_t)&__end__, end=(uintptr_t)&__HeapLimit;
	const uint32_t configured=KEYCORE_RUNTIME_HEAP_BUDGET_BYTES;
	volatile keycore_heap_metrics_t* m=&keycore_runtime_memory.heap;
	const uintptr_t current=(uintptr_t)__real__sbrk(0);
	m->budget=configured;
	if(end>=start && end-start<configured){ m->budget=(uint32_t)(end-start); }
	if(!keycore_heap_budget_allows(start,end,current,configured,incr)){
		keycore_memory_increment(&m->budget_rejected);
		keycore_heap_observe(m,start,end,current,1);
		errno=ENOMEM;
		return (void*)-1;
	}
	void* result=__real__sbrk(incr);
	keycore_heap_observe(m,start,end,(uintptr_t)__real__sbrk(0),result==(void*)-1);
	if(result==(void*)-1){ errno=ENOMEM; }
	return result;
}
