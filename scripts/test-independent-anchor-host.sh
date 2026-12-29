#!/bin/sh
# 0092のプロセス停止・競合試験。実際の外部サービスや製品資格情報には接続しない。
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
	mkdir "$work/$cxx"
	for test in independent_anchor independent_anchor_sqlite; do
		"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
			-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" \
			"$root/tests/$test.cpp" "$MBEDCRYPTO_LIB" -lsqlite3 -o "$work/test"
		timeout 60 "$work/test" "$work/$cxx"
	done
	set -- -std=c++14 -Wall -Wextra -Werror -pedantic -DKEYCORE_OATH_TOTP=1 -DKEYCORE_OATH_HOTP=1 \
		-I"$root/keycore/include" -I"$root/keycore/auth/secret" -I"$root/keycore/auth/oath" -I"$MBEDTLS_DIR/include"
	"$cxx" "$@" -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie \
		"$root/tests/anchor_load.cpp" "$MBEDCRYPTO_LIB" -o "$work/short"
	"$work/short"
	if [ "${KEYCORE_ANCHOR_LOAD:-0}" = 1 ]; then
		"$cxx" "$@" -O2 "$root/tests/anchor_load.cpp" "$MBEDCRYPTO_LIB" -o "$work/load"
		"$work/load" --load
	fi
done
if command -v arm-none-eabi-g++ >/dev/null; then
	arm-none-eabi-g++ -mcpu=cortex-m33 -mthumb -Os -std=c++14 -Wall -Wextra -Werror \
		-ffreestanding -fno-rtti -fno-exceptions -fstack-usage -Wstack-usage=2048 \
		-c "$root/tests/independent_anchor_arm.cpp" -o "$work/anchor.o"
	arm-none-eabi-size "$work/anchor.o"
	awk -F '\t' '$2>max {max=$2} END {if (!max) exit 1; print "Largest reported anchor frame:",max,"bytes"}' "$work/anchor.su"
else
	printf 'SKIP: Cortex-M33 compile (arm-none-eabi-g++ required)\n'
fi
