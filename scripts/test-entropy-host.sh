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
	for test in secret_buffer; do
		"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/auth/entropy" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$work/sha256.o" "$work/platform_util.o" -o "$work/test"
		"$work/test"
	done
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/include" -I"$root/keycore/auth/entropy" "$root/tests/manager_entropy_supplement_route.cpp" -o "$work/manager-supplement"
	"$work/manager-supplement"
	# ホストの最適化済みバイナリで消去呼出しが残ることを検査する。
	"$compiler" -std=c11 -O2 -I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR/library" -c "$MBEDTLS_DIR/library/platform_util.c" -o "$work/zero.o"
	"$cxx" -std=c++14 -O2 -Wall -Wextra -Werror -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/secret_buffer.cpp" "$work/zero.o" -o "$work/release"
	"$work/release"
	objdump -d "$work/release" > "$work/disassembly"
	sed -n '/<destroy_secret>:/,/^$/p' "$work/disassembly" | grep 'mbedtls_platform_zeroize'
done
