#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// 失敗は非ゼロを返す。初期化を補助入力で代替しない。
int keycore_rng_initialize(void);
int keycore_rng_available(void);
int keycore_rng_reseed(void);
int keycore_rng_fill(uint8_t* out,size_t size);
int keycore_rng_supplement(const uint8_t* data,size_t size);
#ifdef __cplusplus
}
#endif
