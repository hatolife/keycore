#!/bin/sh
# 試験専用のMbed TLS、使い捨ての証明書、相互TLSで個別取得またはアンカー更新を実行する。
set -eu
ulimit -c 0
[ "$#" -le 1 ] || exit 2
case "${1:-}" in
	'') mode=vault; flag=; symbol=mbedtls_pkcs5_pbkdf2_hmac_ext ;;
	--relay) mode=relay ;;
	--concurrent) mode=concurrent ;;
	--anchor) mode=anchor; flag=-DKEYCORE_TEST_ANCHOR_TLS=1; symbol=mbedtls_md_hmac ;;
	*) printf 'Usage: sh scripts/test-vault-tls-arm.sh [--anchor|--relay|--concurrent]\n' >&2; exit 2 ;;
esac
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
MBEDTLS_DIR=$(CDPATH= cd -- "$MBEDTLS_DIR" && pwd)
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
umask 077
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
testdir="$root/tests/arm_vault_tls"
cfg="$testdir/config.h"
cd "$work"
cflags="-mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mcmse -Os -ffunction-sections -fdata-sections -fstack-usage"
cmake -S "$MBEDTLS_DIR" -B build -G Ninja -DCMAKE_SYSTEM_NAME=Generic \
	-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_C_COMPILER=arm-none-eabi-gcc \
	-DCMAKE_C_FLAGS="$cflags -I$MBEDTLS_DIR -DMBEDTLS_CONFIG_FILE=\\\"$cfg\\\"" \
	-DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DMBEDTLS_FATAL_WARNINGS=OFF
cmake --build build --target mbedtls mbedx509 mbedcrypto
lib="$work/build/library"
if [ "$mode" = relay ] || [ "$mode" = concurrent ]; then
	export MBEDTLS_DIR
	sh "$root/scripts/test-vault-relay-arm.sh" "$root" "$lib" "$mode"
	exit 0
fi
arm-none-eabi-g++ $flag -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mcmse -Os -std=c++14 \
	-Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables \
	-ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=6144 -nostdlib -Wl,--fatal-warnings,--gc-sections \
	-Wl,--wrap=calloc,--wrap=free "-DMBEDTLS_CONFIG_FILE=\"$testdir/config.h\"" \
	-I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR" -I"$root/keycore/include" "-T$testdir/link.ld" \
	"$testdir/main.cpp" "$testdir/startup.cpp" -L"$lib" -Wl,--start-group -lmbedtls -lmbedx509 -lmbedcrypto \
	-lc -lm -lgcc -Wl,--end-group -o vault.elf
arm-none-eabi-size -A vault.elf | grep -E '^\.(text|bss|data|stack|simulated|owner)'
arm-none-eabi-nm --defined-only vault.elf > symbols
for fn in __wrap_calloc __wrap_free mbedtls_ssl_handshake_step mbedtls_ssl_get_peer_cert "$symbol"; do
	grep -q " T $fn$" symbols || exit 1
done
if grep -Eq ' T (calloc|free|malloc|_sbrk)$' symbols; then exit 1; fi
for run in 1 2 3; do
	python3 "$testdir/identities.py" "$work/input-$run.bin"
	test "$(wc -c < "$work/input-$run.bin")" -eq 2512
	timeout 240 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
		-semihosting-config enable=on,target=native -kernel vault.elf -device "loader,file=input-$run.bin,addr=0x101a0000,force-raw=on"
	printf 'AN505 ephemeral mutual TLS %s %s PASS\n' "$mode" "$run"
done
