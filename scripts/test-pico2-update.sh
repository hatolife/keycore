#!/bin/sh
# 実機・製品鍵・外部サービスを必要としない0120・0126・0127の更新検証。
set -eu
umask 077
ulimit -c 0
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
arm=
if [ "${1:-}" = --run-arm ]; then arm=--run-arm; shift; fi
if [ "$#" != 1 ] || [ -n "${SECURE_BOOT_PKEY:-}" ]; then
	printf 'Usage: sh scripts/test-pico2-update.sh [--run-arm] build/<rp2350-evaluation-run> (test keys only)\n' >&2
	exit 2
fi
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to the matching host libmbedcrypto.a}"
run=$(CDPATH= cd -- "$1" && pwd)
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$root/third_party/local/picotool" "$PICOTOOL_REV"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
sh "$root/scripts/check-pico2-verifier.sh" "$run" update
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for cxx in g++ clang++; do
	"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" \
		"$root/tests/pico2_update.cpp" "$MBEDCRYPTO_LIB" -o "$work/$cxx"
done
TMPDIR="$work" python3 "$root/tests/pico2_signing.py" $arm "$run/verified" "$work/g++" "$work/clang++"
