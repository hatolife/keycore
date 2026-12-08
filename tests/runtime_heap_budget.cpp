#include "../keycore/platform/rp2040/runtime_heap_budget.h"
#include <climits>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{ if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// 物理境界、明示予算、縮小、極端な増分を検査する。
void testBudget(){
	CHECK(keycore_heap_budget_allows(100,200,100,100,100));
	CHECK(!keycore_heap_budget_allows(100,200,100,100,101));
	CHECK(keycore_heap_budget_allows(100,200,140,60,20));
	CHECK(!keycore_heap_budget_allows(100,200,140,60,21));
	CHECK(keycore_heap_budget_allows(100,200,160,60,0));
	CHECK(keycore_heap_budget_allows(100,200,160,60,-60));
	CHECK(!keycore_heap_budget_allows(100,200,160,60,-61));
	CHECK(!keycore_heap_budget_allows(100,200,100,100,INT_MIN));
	CHECK(!keycore_heap_budget_allows(100,200,100,100,INT_MAX));
	CHECK(!keycore_heap_budget_allows(100,200,99,100,1));
	CHECK(!keycore_heap_budget_allows(100,200,201,100,-1));
	CHECK(!keycore_heap_budget_allows(200,100,100,100,0));
	CHECK(!keycore_heap_budget_allows(100,200,161,60,0));
	CHECK(keycore_heap_budget_allows(100,200,100,0,0));
	CHECK(!keycore_heap_budget_allows(100,200,100,0,1));
	CHECK(keycore_heap_budget_allows(UINTPTR_MAX-100,UINTPTR_MAX,UINTPTR_MAX-1,100,1));
	CHECK(!keycore_heap_budget_allows(UINTPTR_MAX-100,UINTPTR_MAX,UINTPTR_MAX-1,100,2));
}
int main(){ testBudget(); std::cout<<"runtime heap budget PASS\n"; }
