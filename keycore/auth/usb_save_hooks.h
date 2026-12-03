#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// 予約版TinyUSBのキュー投入時とタスク処理時にのみ呼ぶ。
void keycore_usb_stamp_event(bool setup,bool invalidate,uint32_t* generation,uint32_t* sequence);
void keycore_usb_setup_event(uint32_t generation,uint32_t sequence,uint8_t type,uint8_t request,uint16_t value,uint16_t index,uint16_t length);
void keycore_usb_transfer_event(uint32_t generation,uint32_t sequence,uint8_t endpoint,bool success,uint32_t bytes);
// 設定HID応答の生成時と外側タスクからのみ呼ぶ。
bool keycore_usb_save_response(uint8_t interface_number,const uint8_t* data,size_t size,uint32_t board,uint32_t token);
bool keycore_usb_set_consume(uint8_t interface_number,size_t size);
bool keycore_usb_save_consume(uint32_t board,uint32_t token);
void keycore_usb_save_invalidate(void);
void keycore_usb_save_traffic(bool control);
bool keycore_usb_save_permitted(uint32_t board,uint32_t token);
void keycore_usb_save_revoke(void);
#ifdef __cplusplus
}
#endif
