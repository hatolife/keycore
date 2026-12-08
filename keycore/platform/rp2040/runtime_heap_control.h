#pragma once
#include "runtime_heap_budget.h"
#include "runtime_memory_metrics.h"

typedef void* (*keycore_sbrk_fn)(int);
// 呼出し側が排他を保持する。割当器本体の管理領域や断片化は管理しない。
static inline void* keycore_heap_extend(volatile keycore_heap_metrics_t* m,uintptr_t start,uintptr_t end,uint32_t budget,int increment,keycore_sbrk_fn extend){
	const uintptr_t current=(uintptr_t)extend(0);
	m->budget=budget;
	if(end>=start && end-start<budget){ m->budget=(uint32_t)(end-start); }
	if(!keycore_heap_budget_allows(start,end,current,budget,increment)){
		keycore_memory_increment(&m->budget_rejected);
		keycore_heap_observe(m,start,end,current,1);
		return (void*)(intptr_t)-1;
	}
	void* result=extend(increment);
	keycore_heap_observe(m,start,end,(uintptr_t)extend(0),result==(void*)(intptr_t)-1);
	return result;
}
