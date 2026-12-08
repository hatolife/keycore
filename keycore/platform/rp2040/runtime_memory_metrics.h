#pragma once
#include <stdint.h>
#include <stddef.h>

#define KEYCORE_MEMORY_MARKER UINT32_C(0xa5c39e71)
#if defined(__GNUC__)
#define KEYCORE_MEMORY_INLINE static inline __attribute__((always_inline))
#else
#define KEYCORE_MEMORY_INLINE static inline
#endif
// 公開するのは容量・使用量・回数・異常フラグのみとする。
typedef struct {
	uint32_t capacity, painted_words, peak, samples, launches, invalid, bottom_touched;
} keycore_stack_metrics_t;
typedef struct {
	uint32_t capacity, current, peak, requests, failed, invalid, budget, budget_rejected;
	uint32_t arena, allocated, allocated_peak, free_bytes, free_blocks, allocation_samples, allocation_invalid;
	uint32_t try_requests, try_failed;
} keycore_heap_metrics_t;
typedef struct {
	uint32_t version;
	keycore_stack_metrics_t stack[2];
	keycore_heap_metrics_t heap;
} keycore_runtime_memory_t;
KEYCORE_MEMORY_INLINE void keycore_memory_increment(volatile uint32_t* value){ if(*value!=UINT32_MAX){ ++*value; } }
// 呼出し側は同じコアの割込みを停止し、現SPより下だけを渡す。
KEYCORE_MEMORY_INLINE int keycore_stack_begin(volatile keycore_stack_metrics_t* m,volatile uint32_t* bottom,uint32_t words,uint32_t free_words){
	m->painted_words=0;
	if(!bottom || !words || words>UINT32_MAX/4 || free_words>words || !free_words){ m->invalid=1; return 0; }
	m->capacity=words*4;
	for(uint32_t i=0;i<free_words;++i){ bottom[i]=KEYCORE_MEMORY_MARKER; }
	m->painted_words=free_words;
	const uint32_t used=(words-free_words)*4;
	if(used>m->peak){ m->peak=used; }
	keycore_memory_increment(&m->launches); return 1;
}
// 現SPより上は読まない。マーカー一致による過小計測は残るため、安全余裕の保証には使わない。
KEYCORE_MEMORY_INLINE int keycore_stack_sample(volatile keycore_stack_metrics_t* m,const volatile uint32_t* bottom,uint32_t words,uint32_t free_words){
	if(!bottom || !words || words>UINT32_MAX/4 || words*4!=m->capacity || !m->painted_words || m->painted_words>words || free_words>words){ m->invalid=1; return 0; }
	uint32_t limit=m->painted_words;
	if(free_words<limit){ limit=free_words; }
	uint32_t i=0;
	while(i<limit && bottom[i]==KEYCORE_MEMORY_MARKER){ ++i; }
	if(!i){ m->bottom_touched=1; }
	const uint32_t used=(words-i)*4;
	if(used>m->peak){ m->peak=used; }
	keycore_memory_increment(&m->samples); return 1;
}
// _sbrkの現在位置をヒープ先頭からの差分で記録する。個々のmalloc生存量ではない。
KEYCORE_MEMORY_INLINE void keycore_heap_observe(volatile keycore_heap_metrics_t* m,uintptr_t start,uintptr_t end,uintptr_t current,int failed){
	keycore_memory_increment(&m->requests);
	if(failed){ keycore_memory_increment(&m->failed); }
	if(end<start || current<start || current>end){ m->invalid=1; return; }
#if UINTPTR_MAX > UINT32_MAX
	if(end-start>UINT32_MAX){ m->invalid=1; return; }
#endif
	m->capacity=(uint32_t)(end-start); m->current=(uint32_t)(current-start);
	if(m->current>m->peak){ m->peak=m->current; }
}
// Newlibのmallinfo集計を記録する。観測時点の値であり、個別の生存量や最大連続空きを保証しない。
KEYCORE_MEMORY_INLINE void keycore_heap_sample_allocation(volatile keycore_heap_metrics_t* m,uint32_t capacity,int arena,int allocated,int free_bytes,int free_blocks){
	if(arena<0 || allocated<0 || free_bytes<0 || free_blocks<0 || (uint32_t)arena>capacity || allocated>arena || free_bytes>arena-allocated){ m->allocation_invalid=1; return; }
	m->arena=(uint32_t)arena; m->allocated=(uint32_t)allocated; m->free_bytes=(uint32_t)free_bytes; m->free_blocks=(uint32_t)free_blocks;
	if(m->allocated>m->allocated_peak){ m->allocated_peak=m->allocated; }
	keycore_memory_increment(&m->allocation_samples);
}
#undef KEYCORE_MEMORY_INLINE
