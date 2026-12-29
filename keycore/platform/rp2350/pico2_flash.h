#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// 固定評価版のXIPアドレス。ファームウェア、Binding、末尾のE10用領域には書き込まない。
#define KEYCORE_PICO2_DATA_START UINT32_C(0x10102000)
#define KEYCORE_PICO2_DATA_END UINT32_C(0x103fe000)
#define KEYCORE_PICO2_SECTOR UINT32_C(4096)

static inline bool keycore_pico2_data_range(uintptr_t address,size_t length){
	return length && address>=KEYCORE_PICO2_DATA_START && address<KEYCORE_PICO2_DATA_END &&
		length<=KEYCORE_PICO2_DATA_END-address;
}

static inline bool keycore_pico2_sectors(uintptr_t address,size_t length){
	return !(address%KEYCORE_PICO2_SECTOR) && !(length%KEYCORE_PICO2_SECTOR) &&
		keycore_pico2_data_range(address,length);
}
