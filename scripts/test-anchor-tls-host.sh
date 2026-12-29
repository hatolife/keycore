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
python3 - "$root/tests/test_manager_paired_tls_candidate.py" <<'PY'
import runpy
from pathlib import Path
import sys
m = runpy.run_path(sys.argv[1])
root = Path.cwd()
for ca in ('ca','other-ca'):
	m['generate_ca'](root,ca)
for name in ('server','registered','unknown','foreign'):
	m['generate_leaf'](root,name,'other-ca' if name=='foreign' else 'ca',name=='server')
PY
for cxx in g++ clang++; do
	"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all "$root/tests/anchor_wire.cpp" -o wire
	python3 "$root/tests/anchor_wire.py" | ./wire
	"$cxx" -std=c++14 -O1 -Wall -Wextra -Werror -pedantic -fno-omit-frame-pointer -fno-pie -no-pie \
		-fsanitize=address,undefined -fno-sanitize-recover=all -I"$MBEDTLS_DIR/include" \
		"$root/tests/anchor_tls.cpp" "$lib/libmbedtls.a" "$lib/libmbedx509.a" "$lib/libmbedcrypto.a" \
		-lssl -lcrypto -lsqlite3 -o anchor
	timeout 90 ./anchor "$cxx"
done
