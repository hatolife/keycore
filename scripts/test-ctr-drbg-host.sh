#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned public upstream Mbed TLS source}"
MBEDTLS_DIR=$(CDPATH= cd -- "$MBEDTLS_DIR" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for compiler in gcc clang; do
	case "$compiler" in gcc) cxx=g++ ;; clang) cxx=clang++ ;; esac
	set --
	for source in aes aesni aesce ctr_drbg platform_util platform sha256; do
		"$compiler" -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR/library" -c "$MBEDTLS_DIR/library/$source.c" -o "$work/$source.o"
		set -- "$@" "$work/$source.o"
	done
	for test in ctr_drbg_backend raw_bit_health experimental_binary_source rosc_clock_health rp2350_trng; do
		"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread -I"$root/keycore/auth/entropy" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$@" -o "$work/test"
		"$work/test"
	done
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread -DENABLE_EMULATION -I"$root/keycore/auth/entropy" -I"$MBEDTLS_DIR/include" "$root/tests/rng_service.cpp" "$root/keycore/auth/entropy/rng_service.cpp" "$@" -o "$work/test"
	"$work/test"
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -pthread -DENABLE_EMULATION -I"$root/keycore/include" -I"$root/keycore/auth/entropy" -I"$MBEDTLS_DIR/include" "$root/tests/manager_entropy_dispatch.cpp" "$root/keycore/auth/entropy/rng_service.cpp" "$@" -o "$work/test"
	"$work/test"
done
