#!/bin/sh
# 0092のローカル相互TLS評価。ソケット対だけを使い、外部接続・実鍵の持込みを行わない。
set -eu
umask 077
ulimit -c 0
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
: "${MBEDTLS_LIB_DIR:?Set MBEDTLS_LIB_DIR to the corresponding Mbed TLS libraries}"
MBEDTLS_DIR=$(CDPATH= cd -- "$MBEDTLS_DIR" && pwd)
lib=$(CDPATH= cd -- "$MBEDTLS_LIB_DIR" && pwd)
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
cd "$work"
python3 "$root/tests/anchor_tls_credentials.py"
for cxx in g++ clang++; do
	"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all "$root/tests/anchor_wire.cpp" -o wire
	python3 "$root/tests/anchor_wire.py" | ./wire
	for test in anchor_tls anchor_client vault_anchor_tls assertion_counter_tls; do
		"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
			-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" -I"$root/keycore/include" \
			"$root/tests/$test.cpp" "$lib/libmbedtls.a" "$lib/libmbedx509.a" "$lib/libmbedcrypto.a" \
			-lssl -lcrypto -lsqlite3 -o anchor
		if [ "$test" != anchor_tls ] && [ "$test" != anchor_client ]; then
			python3 "$root/tests/device_keys_vectors.py" | timeout 150 ./anchor "$cxx"
		else
			timeout 90 ./anchor "$cxx"
		fi
	done
done
