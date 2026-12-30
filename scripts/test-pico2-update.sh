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
sdk="${PICO_SDK_PATH:-$root/third_party/local/pico-sdk}"
verify_upstream_checkout "$sdk" "$PICO_SDK_REV"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
sh "$root/scripts/check-pico2-verifier.sh" "$run" update
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
g++ -std=c++14 -O1 -Wall -Wextra -Werror -DNO_PICO_PLATFORM \
	-isystem "$sdk/src/common/boot_picobin_headers/include" -isystem "$root/third_party/local/picotool/bintool" \
	-isystem "$root/third_party/local/picotool/elf" "$root/tests/rollback_metadata.cpp" -o "$work/metadata"
compile(){
	"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" \
		${3:+"$3"} "$root/tests/$1.cpp" "$MBEDCRYPTO_LIB" -o "$work/$2"
}
for cxx in g++ clang++; do
	compile boot_journal journal
	head -c 32 /dev/urandom | "$work/journal"
	compile pico2_update "$cxx"
	compile signed_rollback "$cxx-rollback" -DKEYCORE_TEST_ROLLBACK=1
done
TMPDIR="$work" python3 "$root/tests/pico2_signing.py" $arm "$run/verified" "$work/g++" "$work/clang++"
