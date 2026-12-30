#!/bin/sh
# 0130。相互TLSを標準入出力で中継し、ローカルのOpenSSLから検査する。
set -eu
umask 077
ulimit -c 0
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
: "${MBEDTLS_LIB_DIR:?Set MBEDTLS_LIB_DIR to the corresponding Mbed TLS libraries}"
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
lib=$MBEDTLS_LIB_DIR
for cxx in g++ clang++; do
	"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" -I"$root/keycore/include" \
		"$root/tests/vault_relay/host.cpp" "$lib/libmbedtls.a" "$lib/libmbedx509.a" "$lib/libmbedcrypto.a" \
		-Wl,--wrap=calloc -o "$work/host"
	python3 "$root/tests/vault_relay/client.py" "$work/host"
	printf '%s: 1024 frame positions, 16 session errors, 8 allocation failures PASS\n' "$cxx"
done
