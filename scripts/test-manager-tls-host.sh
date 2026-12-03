#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to pinned Mbed TLS source}"
: "${MBEDTLS_LIB_DIR:?Set MBEDTLS_LIB_DIR to the matching static libraries}"
. "$root/scripts/upstream-lock.sh"
[ "$(git -C "$MBEDTLS_DIR" rev-parse HEAD)" = "$MBEDTLS_REV" ] || { printf '%s\n' 'Unexpected Mbed TLS revision' >&2; exit 1; }
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
# 試験ごとに鍵を生成し、製品やリポジトリに共通秘密鍵を置かない。
for name in good other; do
	openssl req -new -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -days 1 -subj /CN=keycore.test -addext subjectAltName=DNS:keycore.test -keyout "$work/$name.key" -out "$work/$name.crt" 2>"$work/openssl.log"
done
for cxx in g++ clang++; do
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/auth/transport" -I"$MBEDTLS_DIR/include" "$root/tests/manager_tls_mbedtls.cpp" "$MBEDTLS_LIB_DIR/libmbedtls.a" "$MBEDTLS_LIB_DIR/libmbedx509.a" "$MBEDTLS_LIB_DIR/libmbedcrypto.a" -o "$work/test"
	"$work/test" "$work/good.crt" "$work/good.key" "$work/other.crt" "$work/other.key"
done
