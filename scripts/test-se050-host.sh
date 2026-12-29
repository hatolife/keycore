#!/bin/sh
# 0122。実チップや製品鍵を使用せず、OpenSSL 3の一時鍵と固定Mbed TLSで相互検証する。
set -eu
umask 077
ulimit -c 0
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to the matching host libmbedcrypto.a}"
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for cxx in g++ clang++; do
	"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" \
		"$root/tests/se050.cpp" "$MBEDCRYPTO_LIB" -lcrypto -o "$work/test"
	"$work/test"
	"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" \
		"$root/tests/se050_bus.cpp" "$MBEDCRYPTO_LIB" -o "$work/bus"
	"$work/bus"
	"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" \
		"$root/tests/element_registry.cpp" "$MBEDCRYPTO_LIB" -lcrypto -o "$work/registry"
	python3 "$root/tests/se050_enrollment.py" | "$work/registry"
done
