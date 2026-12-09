#pragma once
#include "runtime_heap_budget.h"
#include "runtime_memory_metrics.h"
#include <errno.h>

typedef void* (*keycore_sbrk_fn)(int);
typedef void* (*keycore_calloc_fn)(size_t,size_t);
// 呼出し側がNewlib内部排他を保持する。積の溢れは割当器を呼ばず失敗として記録する。
static inline void* keycore_heap_try_calloc(volatile keycore_heap_metrics_t* m,size_t count,size_t size,keycore_calloc_fn allocate){
	keycore_memory_increment(&m->try_requests);
	void* result=NULL;
	if(!size || count<=SIZE_MAX/size){ result=allocate(count,size); }
	if(!result){ keycore_memory_increment(&m->try_failed); errno=ENOMEM; }
	return result;
}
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
	const uintptr_t after=(uintptr_t)extend(0);
	const int failed=result==(void*)(intptr_t)-1;
	keycore_heap_observe(m,start,end,after,failed);
	// SDKの戻り値と実際の位置が矛盾する場合、正常な計測結果として扱わない。既に実行した拡張は巻き戻さない。
	uintptr_t expected=current;
	if(!failed){
		if(increment>=0){ expected+=(uintptr_t)increment; }
		else{ expected-=(uintptr_t)(-(increment+1))+1; }
	}
	if(after!=expected || (!failed && (uintptr_t)result!=current)){ m->invalid=1; }
	return result;
}
