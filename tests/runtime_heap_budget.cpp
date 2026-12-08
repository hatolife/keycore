#include "../keycore/platform/rp2040/runtime_heap_control.h"
#include <array>
#include <climits>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <thread>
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
// 固定SDKのsbrkを模擬し、拒否時に拡張を呼ばないことと失敗時の位置維持を検査する。
std::array<unsigned char,128> arena{};
size_t offset=0, changes=0;
bool fail=false;
void* mockSbrk(int increment){
	void* old=arena.data()+offset;
	if(increment){
		++changes;
		if(fail){ return reinterpret_cast<void*>(intptr_t(-1)); }
		CHECK(keycore_heap_budget_allows(reinterpret_cast<uintptr_t>(arena.data()),reinterpret_cast<uintptr_t>(arena.data()+arena.size()),reinterpret_cast<uintptr_t>(old),arena.size(),increment));
		offset=static_cast<size_t>(static_cast<int>(offset)+increment);
	}
	return old;
}
void testExtend(){
	keycore_heap_metrics_t m{};
	const auto start=reinterpret_cast<uintptr_t>(arena.data()),end=start+arena.size();
	const auto rejected=reinterpret_cast<void*>(intptr_t(-1));
	auto call=[&](int incr){ return keycore_heap_extend(&m,start,end,64,incr,mockSbrk); };
	CHECK(call(32)==arena.data() && offset==32 && m.current==32 && m.peak==32 && m.budget==64 && m.capacity==128);
	CHECK(call(33)==rejected && offset==32 && changes==1 && m.failed==1 && m.budget_rejected==1);
	CHECK(call(INT_MIN)==rejected && changes==1 && m.failed==2);
	fail=true;
	CHECK(call(16)==rejected && offset==32 && changes==2 && m.failed==3 && m.budget_rejected==2);
	fail=false;
	CHECK(call(32)==arena.data()+32 && offset==64 && m.peak==64);
	CHECK(call(-64)==arena.data()+64 && !offset && m.current==0 && m.peak==64);
	CHECK(call(-1)==rejected && !offset && changes==4);
	CHECK(call(0)==arena.data() && m.requests==8 && m.failed==4 && m.budget_rejected==3);
	CHECK(keycore_heap_extend(&m,start,end,0,1,mockSbrk)==rejected && !offset && m.budget==0);
}
// 2スレッドが排他の下で同じ予算を使用しても、確保範囲の重複や超過を生じないことを確認する。
void testConcurrentExtend(){
	offset=changes=0; fail=false;
	keycore_heap_metrics_t m{};
	const auto start=reinterpret_cast<uintptr_t>(arena.data()),end=start+arena.size();
	std::mutex mutex;
	std::array<unsigned,64> owners{};
	auto worker=[&](unsigned id){
		for(unsigned i=0;i<64;++i){
			std::lock_guard<std::mutex> lock(mutex);
			void* p=keycore_heap_extend(&m,start,end,owners.size(),1,mockSbrk);
			if(p==reinterpret_cast<void*>(intptr_t(-1))){ continue; }
			const auto index=reinterpret_cast<uintptr_t>(p)-start;
			CHECK(index<owners.size() && owners[index]==0);
			owners[index]=id;
		}
	};
	std::thread first(worker,1),second(worker,2);
	first.join(); second.join();
	for(auto id:owners){ CHECK(id==1 || id==2); }
	CHECK(offset==64 && changes==64 && m.requests==128 && m.failed==64 && m.budget_rejected==64 && m.peak==64);
}
int main(){ testBudget(); testExtend(); testConcurrentExtend(); std::cout<<"runtime heap budget PASS\n"; }
