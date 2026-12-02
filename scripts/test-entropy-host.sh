#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned public upstream Mbed TLS source}"
MBEDTLS_DIR=$(CDPATH= cd -- "$MBEDTLS_DIR" && pwd)
# ホスト試験専用の一時ファイルだけを生成する。
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for compiler in gcc clang; do
	case "$compiler" in gcc) cxx=g++ ;; clang) cxx=clang++ ;; esac
	for source in sha256 platform_util; do
		"$compiler" -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR/library" -c "$MBEDTLS_DIR/library/$source.c" -o "$work/$source.o"
	done
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/auth/entropy" -I"$MBEDTLS_DIR/include" "$root/tests/timing_entropy.cpp" "$work/sha256.o" "$work/platform_util.o" -o "$work/test"
	"$work/test"
done
