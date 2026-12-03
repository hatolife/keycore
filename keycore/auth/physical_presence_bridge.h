#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
bool keycore_presence_begin(uint32_t now,uint32_t timeout);
// 0は待機中、1は承認成立、2は拒否または失効。
int keycore_presence_poll(bool bootsel,uint32_t now);
void keycore_presence_end(void);
#ifdef __cplusplus
}
#endif
