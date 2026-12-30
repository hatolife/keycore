#!/bin/sh
# 0130・0131。相互TLSを標準入出力で中継し、ローカルのOpenSSLから検査する。
set -eu
umask 077
ulimit -c 0
[ "$#" -le 1 ] || exit 2
case "${1:-}" in
	'') mode=single ;;
	--concurrent) mode=concurrent ;;
	*) printf 'Usage: sh scripts/test-vault-relay-host.sh [--concurrent]\n' >&2; exit 2 ;;
esac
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
	set -- -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" -I"$root/keycore/include"
	if [ "$mode" = concurrent ]; then
		"$cxx" "$@" "$root/tests/vault_relay/anchor_peer.cpp" -lssl -lcrypto -lsqlite3 -o "$work/peer"
		set -- "$@" -DKEYCORE_VAULT_RELAY_ANCHORS=1
	fi
	"$cxx" "$@" \
		"$root/tests/vault_relay/host.cpp" "$lib/libmbedtls.a" "$lib/libmbedx509.a" "$lib/libmbedcrypto.a" \
		-Wl,--wrap=calloc -o "$work/host"
	set -- "$work/host"
	if [ "$mode" = concurrent ]; then set -- "$@" --anchors "$work/peer"; fi
	python3 "$root/tests/vault_relay/client.py" "$@"
	printf '%s: 1024 frame positions, 16 session errors, 8 allocation failures PASS\n' "$cxx"
done
