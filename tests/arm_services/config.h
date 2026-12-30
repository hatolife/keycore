#pragma once
// 0135。保管庫の相互TLSとチップの保護通信で同じMbed TLSを使う。
#include "../arm_vault_tls/config.h"
#define MBEDTLS_CMAC_C
#define MBEDTLS_CIPHER_MODE_CBC
