#define _GNU_SOURCE
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#define CHECK(x) do { if(!(x)){ fprintf(stderr,"%d: %s\n",__LINE__,#x); exit(1); } }while(0)
#define FLASH_SECTOR_SIZE 4096
#define FLASH_PAGE_SIZE 256
#define XIP_BASE 0x10000000u
// 24KiB比較版と48KiB版を個別のLinux匿名メモリとして模擬する。
#if defined(KEYCORE_HISTORY_RESERVED_48K)
#define HISTORY_START 0xf4000u
#define HISTORY_START_ASM "0x100f4000"
#define HISTORY_BINARY_END_ASM "0x100f3000"
#else
#define KEYCORE_HISTORY_RESERVED_CANDIDATE 1
#define HISTORY_START 0xfa000u
#define HISTORY_START_ASM "0x100fa000"
#define HISTORY_BINARY_END_ASM "0x100f9000"
#endif
#define HISTORY_NEW_SIZE (0xfe000u-HISTORY_START)
#define HISTORY_TOTAL_SIZE (0x100000u-HISTORY_START)
__asm__(".globl __flash_binary_start\n.set __flash_binary_start,0x10000000\n.globl __flash_binary_end\n.set __flash_binary_end," HISTORY_BINARY_END_ASM "\n.globl __keycore_reserved_start\n.set __keycore_reserved_start," HISTORY_START_ASM "\n.globl __keycore_reserved_end\n.set __keycore_reserved_end,0x10100000");
static uint32_t FLASH_SIZE_BYTES=0x200000;
static uintptr_t start_data_pool=0x10100000,end_flash=0x10200000,__phymarker_start=0x10100000;
static unsigned ready_pages=0,core=0,erases=0,programs=0,starts=0,ends=0;
static bool flash_available=false,mtx_flash=false,init=true,peer=true,victim=true,parked=false,irq=false,start_ok=true,end_ok=true,dirty_after_start=false;
static unsigned get_core_num(void){ return core; }
static bool mutex_is_initialized(bool* m){ CHECK(m==&mtx_flash); return init; }
static bool mutex_try_enter(bool* m,void* ignored){ (void)ignored; CHECK(m==&mtx_flash); if(*m){ return false; } *m=true; return true; }
static void mutex_exit(bool* m){ CHECK(m==&mtx_flash && *m && !parked && !irq); *m=false; }
bool keycore_flash_peer_available(void){ return peer; }
static bool multicore_lockout_victim_is_initialized(unsigned n){ CHECK(n==1 && mtx_flash); return victim; }
static bool multicore_lockout_start_timeout_us(uint64_t us){ CHECK(us && mtx_flash && victim && !parked); ++starts; if(!start_ok){ return false; } parked=true; if(dirty_after_start){ ++ready_pages; } return true; }
static bool multicore_lockout_end_timeout_us(uint64_t us){ CHECK(us && mtx_flash && parked && !irq); ++ends; if(!end_ok){ return false; } parked=false; return true; }
static _Noreturn void panic(const char* message){ (void)message; CHECK(mtx_flash && !irq); exit(77); }
static uint32_t save_and_disable_interrupts(void){ CHECK(mtx_flash && parked && !irq); irq=true; return 42; }
static void restore_interrupts(uint32_t value){ CHECK(value==42 && irq); irq=false; }
static void flash_range_erase(size_t off,size_t size){ CHECK(mtx_flash && parked && irq && size==4096 && off>=HISTORY_START && off+size<=0xfe000); ++erases; memset((void*)(XIP_BASE+off),0xff,size); }
static void flash_range_program(size_t off,const uint8_t* in,size_t size){ CHECK(mtx_flash && parked && irq && size==256 && off>=HISTORY_START && off+size<=0xfe000 && (uintptr_t)in%4==0); ++programs; memcpy((void*)(XIP_BASE+off),in,size); }
#include "reserved_port.inc"
static bool permission=true;
static unsigned checks=0;
static bool write_check(void){ CHECK(mtx_flash && parked && irq); ++checks; return permission; }
static bool restore_boot(void){
	uint8_t* ram=(uint8_t*)0x20000000u;
	CHECK(mtx_flash && !parked && !irq);
	CHECK(keycore_flash_read(0xfe000,ram,256) && ram[0]==0x11);
	CHECK(keycore_flash_read(HISTORY_START,ram,256));
	CHECK(!keycore_flash_erase(HISTORY_START,4096) && !keycore_flash_program(HISTORY_START,ram,256));
	CHECK(!keycore_flash_read(0xfdfff,ram,2) && !keycore_flash_read(0x100000,ram,256));
	return true;
}
int main(void){
	uint8_t* flash=mmap((void*)(XIP_BASE+HISTORY_START),HISTORY_TOTAL_SIZE,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
	uint8_t* ram=mmap((void*)0x20000000,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
	CHECK(flash!=(void*)MAP_FAILED && ram!=(void*)MAP_FAILED);
	memset(flash+HISTORY_NEW_SIZE,0x11,8192);
	victim=false; peer=false; CHECK(keycore_flash_boot_restore(restore_boot)); victim=true; peer=true;
	CHECK(!mtx_flash && !parked && !starts && !erases && !programs);
	CHECK(keycore_flash_enter()==KC_FLASH_ACQUIRED && keycore_flash_arm_write(write_check));
	for(size_t off=HISTORY_START;off<0xfe000;off+=4096){ CHECK(keycore_flash_erase(off,4096)); }
	memset(ram,0x5a,256); CHECK(keycore_flash_program(0xfdf00,ram,256));
	CHECK(!keycore_flash_erase(0xfe000,4096) && !keycore_flash_erase(0xff000,4096) && !keycore_flash_erase(0x100000,4096) && !keycore_flash_erase(HISTORY_START-4096,4096));
	CHECK(!keycore_flash_program(0xfe000,ram,256) && !keycore_flash_program(0xff000,ram,256) && !keycore_flash_program(0x100000,ram,256));
	CHECK(!keycore_flash_read(HISTORY_START-4096,ram,256) && !keycore_flash_read(0x100000,ram,256));
	CHECK(keycore_flash_read(0xff000,ram,256) && ram[0]==0x11);
	permission=false; CHECK(!keycore_flash_erase(HISTORY_START,4096)); permission=true; CHECK(!keycore_flash_erase(HISTORY_START,4096));
	CHECK(keycore_flash_leave() && checks==HISTORY_NEW_SIZE/4096+2 && erases==HISTORY_NEW_SIZE/4096 && programs==1 && starts==1 && ends==1 && !irq);
	for(size_t i=HISTORY_NEW_SIZE;i<HISTORY_TOTAL_SIZE;++i){ CHECK(flash[i]==0x11); }
	CHECK(flash[HISTORY_NEW_SIZE-256]==0x5a && flash[HISTORY_NEW_SIZE-1]==0x5a);
	CHECK(munmap(flash,HISTORY_TOTAL_SIZE)==0 && munmap(ram,4096)==0);
	puts("history reserved port tests PASS"); return 0;
}
