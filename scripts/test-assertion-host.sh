#!/bin/sh
# ホストの通常設定のMbed TLSだけを使用する。秘密をファイルへ書き出さない。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to the matching host libmbedcrypto.a}"
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for cxx in g++ clang++; do
	"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" -I"$root/keycore/include" \
		"$root/tests/assertion_counter.cpp" "$MBEDCRYPTO_LIB" -o "$work/test"
	python3 "$root/tests/assertion_counter_vectors.py" | "$work/test"
done
