#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#if defined(KEYCORE_NATIVE_CM_EXPERIMENT) && KEYCORE_NATIVE_CM_EXPERIMENT
#ifndef ENABLE_EMULATION
#error Native CM experiment is not enabled for product builds
#endif
#ifdef __cplusplus
extern "C" {
#endif
/* 内部借用情報。公開鍵・秘密鍵・拡張秘密を含めない。 */
typedef struct keycore_cm_native_row {
    uint16_t rp_len, account_len, name_len, credential_len, user_len;
    uint8_t rp[253], account[256], name[256], credential[42], user[64];
    uint32_t generation;
} keycore_cm_native_row;
int keycore_cm_verify_pin(const uint8_t *pin, size_t size, uint8_t out[32]);
int keycore_cm_load_root(const uint8_t wrapping[32], uint8_t root[32]);
int keycore_cm_decode_native(const uint8_t root[32], const uint8_t rp_hash[32], uint8_t *envelope, size_t size, keycore_cm_native_row *row);
/* 排他・独立CM権限の確認済み内部呼出し専用。旧形式やインポート鍵は未対応。 */
int keycore_cm_read_slot(const uint8_t wrapping[32], uint8_t slot, keycore_cm_native_row *row);
#ifdef __cplusplus
}
#endif
#endif
