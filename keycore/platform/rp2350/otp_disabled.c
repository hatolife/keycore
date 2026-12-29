#include "pico.h"
#include "picokeys.h"
#include "otp_platform.h"

#if !PICO_RP2350 || !PICO_RP2350A || defined(KEYCORE_PICO2_EVALUATION) == defined(KEYCORE_FG16_EVALUATION)
#error Select one OTP-free RP2350A evaluation
#elif defined(KEYCORE_FG16_EVALUATION)
#if !KEYCORE_FG16_EVALUATION || !KEYCORE_FG16 || defined(RASPBERRYPI_PICO2) || PICO_FLASH_SIZE_BYTES != 16777216
#error FG16 requires 16 MiB Flash
#endif
#elif !KEYCORE_PICO2_EVALUATION || !defined(RASPBERRYPI_PICO2) || defined(KEYCORE_FG16) || PICO_FLASH_SIZE_BYTES != 4194304
#error Pico 2 requires 4 MiB Flash
#endif
// 試験専用。上流の自動OTP移行・鍵書込み・ロックとSecure Boot設定は組み込まない。
// 上流は鍵なしのとき個体番号由来の試験経路を使う。秘密の保護は成立しない。
void otp_platform_init(const uint8_t **first,const uint8_t **second){
	*first=NULL;
	*second=NULL;
}
int otp_platform_enable_secure_boot(uint8_t key,bool lock){
	(void)key;
	(void)lock;
	return PICOKEYS_WRONG_DATA;
}
bool otp_platform_is_secure_boot_enabled(uint8_t *key){
	(void)key;
	return false;
}
bool otp_platform_is_secure_boot_locked(void){ return false; }
