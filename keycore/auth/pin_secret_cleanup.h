#pragma once
#include <stdint.h>
#include <mbedtls/platform_util.h>
#if !defined(__GNUC__) && !defined(__clang__)
#error "PIN secret cleanup requires GCC or Clang"
#endif
// Cのreturnとgotoによるスコープ終了を含め、固定長バッファを消去する。
#define KEYCORE_PIN_WIPE_SIZE(name, count) \
	static inline void keycore_pin_wipe_##name(uint8_t (*value)[count]){ mbedtls_platform_zeroize(*value,sizeof(*value)); }
#define KEYCORE_PIN_WIPE(name) __attribute__((cleanup(keycore_pin_wipe_##name)))
KEYCORE_PIN_WIPE_SIZE(32, 32)
KEYCORE_PIN_WIPE_SIZE(35, 35)
KEYCORE_PIN_WIPE_SIZE(64, 64)
