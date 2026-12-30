#include <cstdint>
#include "../cmse/exit.hpp"
extern "C" void test();
extern "C" volatile std::uint32_t stack_bottom[4096],stack_top[];
extern "C" __attribute__((naked)) void reset(){
	asm volatile(
#ifdef KEYCORE_CMSE_SERVICES
		"ldr r0,=0xe000ed88\n movs r1,#0\n str r1,[r0]\n dsb\n isb\n"
#else
		"ldr r0,=0xe000ed88\n ldr r1,=0x00f00000\n str r1,[r0]\n dsb\n isb\n"
#endif
		"ldr r0,=stack_bottom\n msr msplim,r0\n ldr r1,=stack_top\n ldr r2,=0xaabbccdd\n"
		"1: str r2,[r0],#4\n cmp r0,r1\n blo 1b\n"
#if defined(KEYCORE_CMSE_ELEMENT) || defined(KEYCORE_CMSE_VAULT)
		"bl setup_isolation\n"
#endif
		"b test");
}
static void fault(){ finish(101); }
extern "C" __attribute__((section(".vectors"),used)) const std::uintptr_t vectors[]={
	(std::uintptr_t)stack_top,(std::uintptr_t)reset,(std::uintptr_t)fault,(std::uintptr_t)fault,
	(std::uintptr_t)fault,(std::uintptr_t)fault,(std::uintptr_t)fault,(std::uintptr_t)fault};
// 実時計に接続しない。Mbed TLSの試験時計を使わない経路があれば検査を停止する。
struct timeval;
extern "C" int _gettimeofday(struct timeval*,void*){ finish(102); }
