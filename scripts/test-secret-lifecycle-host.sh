#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned public upstream Mbed TLS source}"
: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to libmbedcrypto built from that source}"
MBEDTLS_DIR=$(CDPATH= cd -- "$MBEDTLS_DIR" && pwd)
. "$root/scripts/upstream-lock.sh"
[ "$(git -C "$MBEDTLS_DIR" rev-parse HEAD)" = "$MBEDTLS_REV" ] || { printf '%s\n' 'Unexpected Mbed TLS revision' >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for cc in gcc clang; do
	case "$cc" in gcc) cxx=g++ ;; clang) cxx=clang++ ;; esac
	for mode in sanitized release; do
		case "$mode" in sanitized) set -- -O2 -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie ;; release) set -- -O2 ;; esac
		"$cc" -std=c11 -Wall -Wextra -Werror "$@" -I"$root/keycore/auth" -I"$MBEDTLS_DIR/include" "$root/tests/pin_secret_cleanup.c" -Wl,--wrap=mbedtls_platform_zeroize "$MBEDCRYPTO_LIB" -o "$work/pin"
		"$work/pin"
		for test in secret_lease manager_secret_lifecycle manager_feature_lease; do
			"$cxx" -std=c++14 -Wall -Wextra -Werror "$@" -I"$root/keycore/include" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$MBEDCRYPTO_LIB" -o "$work/test"
			"$work/test"
		done
	done
done
# ARMではリンク前の検査と製品ELFの検査を区別する。
if command -v arm-none-eabi-gcc >/dev/null 2>&1 && command -v arm-none-eabi-objdump >/dev/null 2>&1; then
	for cpu in cortex-m0plus cortex-m33; do
		arm-none-eabi-gcc -std=c11 -mcpu="$cpu" -mthumb -ffreestanding -O2 -Wall -Wextra -Werror -I"$root/keycore/auth" -I"$MBEDTLS_DIR/include" -c "$root/tests/pin_secret_arm_probe.c" -o "$work/arm.o"
		arm-none-eabi-objdump -dr "$work/arm.o" > "$work/arm-disassembly"
		grep 'R_ARM_THM_CALL.*mbedtls_platform_zeroize' "$work/arm-disassembly"
	done
else
	printf '%s\n' 'SKIP: ARM object probe (arm-none-eabi-gcc/objdump required)'
fi
printf '%s\n' 'NOT RUN: linked product ELF/LTO, full CTAP, hardware'
