#pragma once
// ホスト試験に必要なHMAC・SHA・HKDFを有効化する。製品側の設定は変更しない。
#define MBEDTLS_MD_C
#define MBEDTLS_HKDF_C
#define MBEDTLS_SHA1_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA512_C
