#!/bin/sh
# 0129・0132。TinyCBORとMbed TLSの固定版で一時的な要求と秘密を照合する。
set -eu
umask 077
ulimit -c 0
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to the matching host libmbedcrypto.a}"
cbor=${TINYCBOR_DIR:-"$MBEDTLS_DIR/../tinycbor"}
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
verify_upstream_checkout "$cbor" "$TINYCBOR_REV"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for cc in gcc clang; do
	if [ "$cc" = gcc ]; then cxx=g++; else cxx=clang++; fi
	"$cc" -std=c11 -O1 -fno-omit-frame-pointer -fno-pie -fsanitize=address,undefined -fno-sanitize-recover=all \
		-c "$cbor/src/cborparser.c" -o "$work/cborparser.o"
	for test in assertion_counter assertion_command credential_command; do
		"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
			-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" -I"$root/keycore/include" \
			-isystem "$cbor/src" "$root/tests/$test.cpp" "$work/cborparser.o" "$MBEDCRYPTO_LIB" -o "$work/test"
		case "$test" in
			assertion_counter) vectors=assertion_counter_vectors ;;
			assertion_command) vectors=assertion_vectors ;;
			credential_command) vectors=credential_vectors ;;
		esac
		python3 "$root/tests/$vectors.py" | "$work/test"
	done
done
