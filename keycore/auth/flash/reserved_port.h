#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// 上流の共有mutexを保持したRP2040予約領域専用の操作。通常ビルドには接続しない。
typedef enum { KC_FLASH_ACQUIRED, KC_FLASH_BUSY, KC_FLASH_FAULT } kc_flash_enter_t;
typedef struct {
	size_t capacity;
	uintptr_t binary_start,binary_end,reserved_start,reserved_end,auth_start,auth_end,marker_start,marker_end;
} kc_flash_evidence_t;
bool keycore_flash_peer_available(void);
bool keycore_flash_boot_restore(bool (*restore)(void));
kc_flash_enter_t keycore_flash_enter(void);
bool keycore_flash_leave(void);
// 排他取得後の一回限りの登録。判定はIRQ停止中に各物理操作の直前で呼ばれる。
bool keycore_flash_arm_write(bool (*check)(void));
kc_flash_evidence_t keycore_flash_evidence(void);
bool keycore_flash_read(size_t offset,uint8_t* out,size_t size);
bool keycore_flash_erase(size_t offset,size_t size);
bool keycore_flash_program(size_t offset,const uint8_t* in,size_t size);
#ifdef __cplusplus
}
#endif
