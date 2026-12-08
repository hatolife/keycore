#pragma once
#include <stdint.h>

// ヒープ拡張前に物理境界と明示予算を検査する。アドレス加算によるオーバーフローを避ける。
static inline int keycore_heap_budget_allows(uintptr_t start,uintptr_t end,uintptr_t current,uint32_t budget,int increment){
	if(end<start || current<start || current>end){ return 0; }
	uintptr_t capacity=end-start;
	if(capacity>budget){ capacity=budget; }
	const uintptr_t used=current-start;
	if(used>capacity){ return 0; }
	if(increment>=0){ return (uintptr_t)increment<=capacity-used; }
	return (uintptr_t)(-(increment+1))+1<=used;
}
