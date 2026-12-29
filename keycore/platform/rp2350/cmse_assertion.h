#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
uint32_t keycore_assertion_begin(uint32_t address,uint32_t bytes);
uint32_t keycore_assertion_poll(uint32_t ticket,uint32_t address,uint32_t bytes);
#ifdef __cplusplus
}
#endif
