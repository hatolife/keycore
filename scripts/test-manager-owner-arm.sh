#!/bin/sh
# 0028: Cortex-M0+のリンク容量のみを調べる。起動コード・UF2・共有鍵を生成しない。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${PICO_FIDO_DIR:=$root/third_party/local/pico-fido}"
: "${MBEDTLS_DIR:=$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls}"
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
sdk="$PICO_FIDO_DIR/pico-keys-sdk"
# PICO_KEYS_REV=7c5f4d9b。製品設定が変わったら利用可能なKDFとリンク条件を再評価する。
printf '%s  %s\n' 814a26a476048a7a65347258547b48e1aec9210aebcd5358c15cf0b23e9a0c35 "$sdk/config/mbedtls_config.h" | sha256sum --check -
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# 通常コンパイラの設定を使用。分離したsysrootでのみ追加フラグを指定する。
cflags="-mcpu=cortex-m0plus -mthumb -Os -ffunction-sections -fdata-sections -fstack-usage ${ARM_CFLAGS:-}"
cxxflags="$cflags -std=c++14 -fno-exceptions -fno-rtti -Wall -Wextra -Werror ${ARM_CXXFLAGS:-}"
cat >"$work/owner.cpp" <<'EOF'
#include "manager_http_credential_change.hpp"
#include "manager_vault_mbedtls.hpp"
using namespace keycore;
struct Store {};
struct Port {};
// 参照先Store・Port、鍵の実体、I/Oバッファ、スタック等の容量は含めない。
extern "C" {
unsigned char change_object[sizeof(ManagerCredentialChange<Store,VaultMbedTlsAead>)];
unsigned char change_route[sizeof(ManagerHttpCredentialChange<Store,VaultMbedTlsAead,Port>)];
unsigned char recovery_object[sizeof(ManagerRecovery<Store,VaultMbedTlsAead>)];
unsigned char recovery_route[sizeof(ManagerHttpRecovery<ManagerRecovery<Store,VaultMbedTlsAead>,Store,Port>)];
}
extern "C" bool keycore_owner_probe(const std::uint8_t* input,std::size_t length,std::uint32_t generation,bool (*rng)(std::uint8_t*,std::size_t)){
	ManagerCredential record; SecretBuffer<32> wrapping;
	return rng && createManagerCredential(record,generation,ManagerKdfMin,input,length,rng) &&
		verifyManagerCredential(record,generation,input,length,&wrapping)==ManagerVerifyResult::Match;
}
EOF
config="$sdk/config/mbedtls_config.h"
# shellcheck disable=SC2086
arm-none-eabi-g++ $cxxflags -I"$root/keycore/auth/secret" -I"$root/keycore/auth" -I"$root/keycore/include" \
	-I"$MBEDTLS_DIR/include" -DMBEDTLS_CONFIG_FILE="\"$config\"" -c "$work/owner.cpp" -o "$work/owner.o"
cmake -S "$MBEDTLS_DIR" -B "$work/build" -G Ninja -DCMAKE_SYSTEM_NAME=Generic \
	-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_C_COMPILER=arm-none-eabi-gcc \
	-DCMAKE_C_FLAGS="$cflags -I$MBEDTLS_DIR -DMBEDTLS_CONFIG_FILE=\\\"$config\\\"" \
	-DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DMBEDTLS_FATAL_WARNINGS=OFF
cmake --build "$work/build" --target mbedcrypto
# 資格情報作成・照合のKDFだけを参照する、実行不能なリンク測定専用ELF。
# shellcheck disable=SC2086
arm-none-eabi-gcc $cflags -nostartfiles -nostdlib -Wl,--entry=keycore_owner_probe,--gc-sections \
	"$work/owner.o" -L"$work/build/library" ${ARM_LDFLAGS:-} -Wl,--start-group \
	-lmbedcrypto -lc -lm -lnosys -lgcc -Wl,--end-group -o "$work/measurement.elf"
arm-none-eabi-nm "$work/measurement.elf" | grep ' T mbedtls_pkcs5_pbkdf2_hmac_ext$'
arm-none-eabi-nm "$work/measurement.elf" | grep ' T mbedtls_hkdf_expand$'
arm-none-eabi-nm -S --radix=d "$work/owner.o" | grep -E ' B (change|recovery)_(object|route)$'
arm-none-eabi-size "$work/measurement.elf"
echo 'LINK ONLY: no boot target, heap/stack peak, KDF timing, USB or product activation.'
