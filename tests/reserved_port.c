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
// SDKの実アドレス範囲だけをLinuxの匿名メモリとして模擬する。
__asm__(".globl __flash_binary_start\n.set __flash_binary_start,0x10000000\n.globl __flash_binary_end\n.set __flash_binary_end,0x100fd000\n.globl __keycore_reserved_start\n.set __keycore_reserved_start,0x100fe000\n.globl __keycore_reserved_end\n.set __keycore_reserved_end,0x10100000");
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
static void flash_range_erase(size_t off,size_t size){ CHECK(mtx_flash && parked && irq && size==4096 && off>=0xfe000 && off+size<=0x100000); ++erases; memset((void*)(XIP_BASE+off),0xff,size); }
static void flash_range_program(size_t off,const uint8_t* in,size_t size){ CHECK(mtx_flash && parked && irq && size==256 && off>=0xfe000 && off+size<=0x100000 && (uintptr_t)in%4==0); ++programs; memcpy((void*)(XIP_BASE+off),in,size); }
#include "reserved_port.inc"
static bool permission=true;
static unsigned checks=0;
static bool write_check(void){ CHECK(mtx_flash && parked && irq); ++checks; return permission; }
static bool restore_boot(void){
	uint8_t* ram=(uint8_t*)0x20000000u;
	CHECK(mtx_flash && !parked && !irq);
	CHECK(keycore_flash_read(0xfe000,ram,256));
	CHECK(!keycore_flash_erase(0xfe000,4096) && !keycore_flash_program(0xfe000,ram,256));
	CHECK(!keycore_flash_leave() && keycore_flash_enter()==KC_FLASH_BUSY);
	CHECK(!keycore_flash_arm_write(write_check));
	return true;
}
int main(int argc,char** argv){
	uint8_t* flash=mmap((void*)0x100fe000,8192,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
	uint8_t* ram=mmap((void*)0x20000000,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);
	CHECK(flash!=(void*)MAP_FAILED && ram!=(void*)MAP_FAILED);
	if(argc==2){
		if(!strcmp(argv[1],"start-timeout")){ start_ok=false; keycore_flash_enter(); }
		if(!strcmp(argv[1],"end-timeout")){ CHECK(keycore_flash_enter()==KC_FLASH_ACQUIRED); end_ok=false; keycore_flash_leave(); }
		return 1;
	}
	CHECK(!keycore_flash_erase(0xfe000,4096) && !keycore_flash_leave());
	CHECK(!keycore_flash_arm_write(write_check));
	victim=false; peer=false; CHECK(keycore_flash_boot_restore(restore_boot)); CHECK(!keycore_flash_boot_restore(restore_boot) && !mtx_flash && !parked && !starts && !erases && !programs); victim=true; peer=true;
	core=1; CHECK(keycore_flash_enter()==KC_FLASH_BUSY); core=0;
	init=false; CHECK(keycore_flash_enter()==KC_FLASH_BUSY); init=true;
	peer=false; CHECK(keycore_flash_enter()==KC_FLASH_BUSY); peer=true;
	mtx_flash=true; CHECK(keycore_flash_enter()==KC_FLASH_BUSY && mtx_flash); mtx_flash=false;
	ready_pages=1; CHECK(keycore_flash_enter()==KC_FLASH_BUSY && !mtx_flash); ready_pages=0;
	flash_available=true; CHECK(keycore_flash_enter()==KC_FLASH_BUSY && !mtx_flash); flash_available=false;
	victim=false; CHECK(keycore_flash_enter()==KC_FLASH_BUSY && !mtx_flash); victim=true;
	FLASH_SIZE_BYTES=0x400000; CHECK(keycore_flash_enter()==KC_FLASH_FAULT && !mtx_flash); FLASH_SIZE_BYTES=0x200000;
	CHECK(!starts && !erases && !programs);
	dirty_after_start=true; CHECK(keycore_flash_enter()==KC_FLASH_BUSY && starts==1 && ends==1 && !mtx_flash && !parked); dirty_after_start=false; ready_pages=0;
	CHECK(keycore_flash_enter()==KC_FLASH_ACQUIRED && mtx_flash && parked);
	CHECK(keycore_flash_enter()==KC_FLASH_BUSY);
	CHECK(!keycore_flash_erase(0xfd000,4096) && !keycore_flash_erase(0x100000,4096) && !keycore_flash_erase(0xfe100,4096));
	CHECK(!keycore_flash_program(0xfe000,flash,256) && !keycore_flash_program(0xfe001,ram,256) && !keycore_flash_program(0xfe000,ram,255));
	CHECK(!keycore_flash_read(0xfefff,ram,2) && !keycore_flash_read(0xfe000,flash,256));
	CHECK(!erases && !programs);
	CHECK(keycore_flash_arm_write(write_check) && !keycore_flash_arm_write(write_check));
	memset(ram,0x5a,256); CHECK(keycore_flash_erase(0xfe000,4096)); CHECK(keycore_flash_program(0xfe000,ram,256)); memset(ram,0,256); CHECK(keycore_flash_read(0xfe000,ram,256)); CHECK(!keycore_flash_program(0xfe000,ram,256)); CHECK(ram[0]==0x5a && ram[255]==0x5a && flash[256]==0xff);
	CHECK(keycore_flash_leave() && !mtx_flash && !parked && !irq && erases==1 && programs==1 && starts==2 && ends==2);
	CHECK(!keycore_flash_program(0xfe000,ram,256));
	CHECK(checks==2);
	CHECK(keycore_flash_enter()==KC_FLASH_ACQUIRED);
	CHECK(!keycore_flash_erase(0xff000,4096) && !keycore_flash_arm_write(write_check) && !irq && checks==2);
	CHECK(keycore_flash_leave());
	CHECK(keycore_flash_enter()==KC_FLASH_ACQUIRED && keycore_flash_arm_write(write_check));
	permission=false; CHECK(!keycore_flash_erase(0xff000,4096) && !irq && checks==3 && erases==1);
	permission=true; CHECK(!keycore_flash_erase(0xff000,4096) && checks==3 && !keycore_flash_arm_write(write_check));
	CHECK(keycore_flash_leave());
	CHECK(keycore_flash_enter()==KC_FLASH_ACQUIRED && keycore_flash_arm_write(write_check));
	CHECK(keycore_flash_erase(0xff000,4096) && checks==4 && erases==2);
	permission=false; CHECK(!keycore_flash_program(0xff000,ram,256) && checks==5 && programs==1 && !irq);
	permission=true; CHECK(!keycore_flash_program(0xff000,ram,256) && checks==5 && programs==1);
	CHECK(keycore_flash_leave() && flash[0]==0x5a && flash[4096]==0xff);
	CHECK(munmap(flash,8192)==0 && munmap(ram,4096)==0);
	puts("reserved port tests PASS"); return 0;
}
