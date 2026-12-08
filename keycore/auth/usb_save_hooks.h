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
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
// 物理OTP用キーボードIN転送だけを追跡する。レポート内容は保持しない。
typedef enum { KEYCORE_USB_OATH_PENDING, KEYCORE_USB_OATH_DELIVERED, KEYCORE_USB_OATH_FAILED } keycore_usb_oath_status;
// 隔離ステージのキーボード記述子と同じINエンドポイントを返す。
uint8_t keycore_oath_keyboard_endpoint(void);
// 物理USB接続の失効ごとに進む。0は利用不能を表し、世代は周回しない。
uint64_t keycore_usb_oath_generation(void);
void keycore_usb_oath_invalidate_session(void);
bool keycore_usb_oath_idle(void);
uint64_t keycore_usb_oath_arm(uint8_t endpoint,size_t size);
bool keycore_usb_oath_reject(uint64_t ticket);
uint64_t keycore_usb_oath_stamp(uint8_t endpoint);
void keycore_usb_oath_transfer(uint64_t ticket,uint8_t endpoint,bool success,uint32_t bytes);
keycore_usb_oath_status keycore_usb_oath_completion(uint64_t ticket);
#endif
#ifdef __cplusplus
}
#endif
