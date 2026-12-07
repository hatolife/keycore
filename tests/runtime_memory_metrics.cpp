#include "../keycore/platform/rp2040/runtime_memory_metrics.h"
#include <array>
#include <cstdlib>
#include <iostream>
#define CHECK(x) do{ if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
// マーカーの範囲、現SP、起動世代を跨ぐ最大量と異常を検査する。
void testStack(){
	std::array<uint32_t,66> storage{};
	storage.fill(0x12345678); auto* bottom=storage.data()+1; keycore_stack_metrics_t m{};
	CHECK(keycore_stack_begin(&m,bottom,64,48) && m.capacity==256 && m.peak==64 && m.launches==1);
	CHECK(storage.front()==0x12345678 && storage.back()==0x12345678 && bottom[48]==0x12345678 && bottom[47]==KEYCORE_MEMORY_MARKER);
	CHECK(keycore_stack_sample(&m,bottom,64,54) && m.peak==64);
	bottom[22]=0; CHECK(keycore_stack_sample(&m,bottom,64,40) && m.peak==168 && !m.bottom_touched);
	CHECK(keycore_stack_sample(&m,bottom,64,8) && m.peak==224);
	CHECK(keycore_stack_begin(&m,bottom,64,50) && m.launches==2 && m.peak==224);
	bottom[0]=0; CHECK(keycore_stack_sample(&m,bottom,64,60) && m.bottom_touched && m.peak==256);
	CHECK(!keycore_stack_sample(&m,bottom,64,65) && m.invalid);
	CHECK(!keycore_stack_begin(&m,bottom,64,65) && !m.painted_words && !keycore_stack_sample(&m,bottom,64,10));
	CHECK(storage.front()==0x12345678 && storage.back()==0x12345678);
	m.launches=UINT32_MAX; CHECK(keycore_stack_begin(&m,bottom,64,32) && m.launches==UINT32_MAX);
}
// ヒープの増減、失敗、境界外、カウンター飽和を検査する。
void testHeap(){
	keycore_heap_metrics_t m{};
	keycore_heap_observe(&m,100,200,100,0); CHECK(m.capacity==100 && !m.current && m.requests==1);
	keycore_heap_observe(&m,100,200,180,0); keycore_heap_observe(&m,100,200,140,0); CHECK(m.current==40 && m.peak==80);
	keycore_heap_observe(&m,100,200,140,1); CHECK(m.failed==1 && m.requests==4 && m.peak==80);
	keycore_heap_observe(&m,100,200,201,0); CHECK(m.invalid && m.current==40);
	m.requests=m.failed=UINT32_MAX; keycore_heap_observe(&m,200,100,150,1); CHECK(m.requests==UINT32_MAX && m.failed==UINT32_MAX);
}
int main(){ testStack(); testHeap(); std::cout<<"runtime memory metrics PASS\n"; }
