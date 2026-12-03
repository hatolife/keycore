// 固定版Pico Keys SDKのlow_flash.c末尾からのみ取り込む。別のmutexを作成しない。
#include "reserved_port.h"
extern uintptr_t end_flash;
extern uint8_t __flash_binary_start,__flash_binary_end,__keycore_reserved_start,__keycore_reserved_end;
static bool kc_flash_active=false, kc_flash_boot_active=false, kc_flash_boot_used=false;
static bool (*kc_flash_write_check)(void)=NULL;
static bool kc_flash_write_denied=false;
static uint8_t kc_flash_page[256] __attribute__((aligned(4)));

kc_flash_evidence_t keycore_flash_evidence(void){
	kc_flash_evidence_t e={FLASH_SIZE_BYTES,(uintptr_t)&__flash_binary_start,(uintptr_t)&__flash_binary_end,(uintptr_t)&__keycore_reserved_start,(uintptr_t)&__keycore_reserved_end,start_data_pool,end_flash,__phymarker_start,__phymarker_start+0x1000u};
	return e;
}
// 明示された候補ビルドだけが新領域を操作できる。旧8KiBの設定は読取り専用にする。
#if defined(KEYCORE_HISTORY_RESERVED_48K)
#if KEYCORE_HISTORY_RESERVED_48K != 1 || defined(KEYCORE_HISTORY_RESERVED_CANDIDATE)
#error Invalid history Flash reservation selection
#endif
static const size_t kc_flash_start=0xf4000u, kc_flash_write_end=0xfe000u;
#elif defined(KEYCORE_HISTORY_RESERVED_CANDIDATE)
#if KEYCORE_HISTORY_RESERVED_CANDIDATE != 1
#error Invalid history Flash candidate selection
#endif
static const size_t kc_flash_start=0xfa000u, kc_flash_write_end=0xfe000u;
#else
static const size_t kc_flash_start=0xfe000u, kc_flash_write_end=0x100000u;
#endif
static bool kc_flash_layout_valid(void){
	const kc_flash_evidence_t e=keycore_flash_evidence();
	return e.capacity==0x200000u && e.binary_start==0x10000000u && e.binary_end>e.binary_start && e.binary_end<=XIP_BASE+kc_flash_start && e.reserved_start==XIP_BASE+kc_flash_start && e.reserved_end==0x10100000u && e.auth_start==0x10100000u && e.auth_end==0x10200000u && e.marker_start==0x10100000u && e.marker_end==0x10101000u && FLASH_SECTOR_SIZE==4096 && FLASH_PAGE_SIZE==256;
}
// 固定版mainのlow_flash_init直後、USB/core1起動前の一回限りの読取り区間とする。
bool keycore_flash_boot_restore(bool (*restore)(void)){
	if(get_core_num()!=0 || kc_flash_boot_used){ return false; }
	kc_flash_boot_used=true;
	if(!restore || kc_flash_active || kc_flash_boot_active || !mutex_is_initialized(&mtx_flash) || !mutex_try_enter(&mtx_flash,NULL)){ return false; }
	if(!kc_flash_layout_valid() || multicore_lockout_victim_is_initialized(1)){ mutex_exit(&mtx_flash); return false; }
	kc_flash_boot_active=true; const bool result=restore(); kc_flash_boot_active=false;
	mutex_exit(&mtx_flash); return result;
}
static bool kc_flash_clean(void){ return ready_pages==0 && !flash_available && keycore_flash_peer_available(); }
static void kc_flash_resume(void){
	// 停止解除の応答を失った場合は通常処理へ戻らない。復旧はシステムの再起動に委ねる。
	if(!multicore_lockout_end_timeout_us(100000u)){ panic("KeyCore Flash lockout release failed"); }
	mutex_exit(&mtx_flash);
}
kc_flash_enter_t keycore_flash_enter(void){
	if(get_core_num()!=0 || kc_flash_active || kc_flash_boot_active || !mutex_is_initialized(&mtx_flash) || !keycore_flash_peer_available()){ return KC_FLASH_BUSY; }
	if(!mutex_try_enter(&mtx_flash,NULL)){ return KC_FLASH_BUSY; }
	if(!kc_flash_layout_valid()){ mutex_exit(&mtx_flash); return KC_FLASH_FAULT; }
	// 起動直後・終了後のcore 1を停止済みと仮定しない。
	if(!kc_flash_clean() || !multicore_lockout_victim_is_initialized(1)){ mutex_exit(&mtx_flash); return KC_FLASH_BUSY; }
	// START送信後のタイムアウトでは他コアの状態が不明になるため再試行しない。
	if(!multicore_lockout_start_timeout_us(100000u)){ panic("KeyCore Flash lockout start failed"); }
	if(!kc_flash_clean()){ kc_flash_resume(); return KC_FLASH_BUSY; }
	kc_flash_write_check=NULL; kc_flash_write_denied=false; kc_flash_active=true; return KC_FLASH_ACQUIRED;
}
bool keycore_flash_leave(void){
	if(get_core_num()!=0 || !kc_flash_active){ return false; }
	kc_flash_write_check=NULL; kc_flash_write_denied=true; kc_flash_active=false; kc_flash_resume(); return true;
}
bool keycore_flash_arm_write(bool (*check)(void)){
	if(get_core_num()!=0 || !kc_flash_active || !check || kc_flash_write_check || kc_flash_write_denied){ return false; }
	kc_flash_write_check=check; return true;
}
// IRQ停止中にだけ呼ぶ。拒否後は同じ排他区間で再許可しない。
static bool kc_flash_can_write(void){
	if(kc_flash_write_denied || !kc_flash_write_check || !kc_flash_write_check()){ kc_flash_write_denied=true; return false; }
	return true;
}
static bool kc_flash_range(size_t offset,size_t size){
	if(get_core_num()!=0 || (!kc_flash_active && !kc_flash_boot_active) || !kc_flash_layout_valid() || !size || offset<kc_flash_start || offset>=0x100000u){ return false; }
	return size<=4096u-offset%4096u;
}
static bool kc_flash_write_range(size_t offset,size_t size){
	return kc_flash_range(offset,size) && offset<kc_flash_write_end && size<=kc_flash_write_end-offset;
}
static bool kc_flash_ram(const void* p,size_t size){
	const uintptr_t addr=(uintptr_t)p;
	return addr>=0x20000000u && addr<0x20042000u && size<=0x20042000u-addr;
}
bool keycore_flash_read(size_t offset,uint8_t* out,size_t size){
	if(!kc_flash_range(offset,size) || !kc_flash_ram(out,size)){ return false; }
	memcpy(out,(const void*)(XIP_BASE+offset),size); return true;
}
bool keycore_flash_erase(size_t offset,size_t size){
	if(!kc_flash_active || !kc_flash_write_range(offset,size) || offset%4096u || size!=4096u){ return false; }
	const uint32_t ints=save_and_disable_interrupts();
	if(!kc_flash_can_write()){ restore_interrupts(ints); return false; }
	flash_range_erase(offset,size); restore_interrupts(ints); return true;
}
bool keycore_flash_program(size_t offset,const uint8_t* in,size_t size){
	if(!kc_flash_active || !kc_flash_write_range(offset,size) || offset%256u || size!=256u || !kc_flash_ram(in,size)){ return false; }
	// 消去済みページだけに書き込み、SDKへは整列したSRAMのページを渡す。
	const uint8_t* current=(const uint8_t*)(XIP_BASE+offset);
	for(size_t i=0;i<size;++i){ if(current[i]!=0xffu){ return false; } }
	memcpy(kc_flash_page,in,size);
	const uint32_t ints=save_and_disable_interrupts();
	if(!kc_flash_can_write()){ restore_interrupts(ints); return false; }
	flash_range_program(offset,kc_flash_page,size); restore_interrupts(ints); return true;
}
