#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${PICO_FIDO_DIR:=$root/third_party/local/pico-fido}"
: "${MBEDTLS_DIR:=$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls}"
MBEDTLS_DIR=$(CDPATH= cd -- "$MBEDTLS_DIR" && pwd)
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
# 固定版チェックアウトまたは公開上流アーカイブを検証する。
if [ -e "$MBEDTLS_DIR/.git" ]; then
	verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
else
	PICO_FIDO_DIR=$(CDPATH= cd -- "$PICO_FIDO_DIR" && pwd)
	[ "$MBEDTLS_DIR" = "$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls" ] || { printf '%s\n' 'Archive Mbed TLS must be inside PICO_FIDO_DIR' >&2; exit 1; }
	python3 "$root/scripts/verify-upstream-archive.py" --fido "$PICO_FIDO_DIR" --sdk "${PICO_SDK_PATH:-$PICO_FIDO_DIR/../pico-sdk}" --picotool "${PICOTOOL_DIR:-$PICO_FIDO_DIR/../picotool}"
fi
work=$(mktemp -d)
trap 'rm -rf "$work"' 0
trap 'exit 1' HUP INT TERM
umask 077
# 既存の事前生成ライブラリ指定を維持し、未指定時は標準ホスト設定から生成する。
if [ -z "${MBEDTLS_LIB_DIR:-}" ]; then
	cmake -S "$MBEDTLS_DIR" -B "$work/build" -G Ninja -DCMAKE_C_COMPILER=gcc -DENABLE_PROGRAMS=OFF -DENABLE_TESTING=OFF -DUSE_SHARED_MBEDTLS_LIBRARY=OFF -DUSE_STATIC_MBEDTLS_LIBRARY=ON
	cmake --build "$work/build" --target mbedtls mbedx509 mbedcrypto
	MBEDTLS_LIB_DIR="$work/build/library"
else
	printf '%s\n' 'Using caller-supplied Mbed TLS libraries; library provenance is not verified.'
fi
# 試験ごとに鍵を生成し、製品やリポジトリに共通秘密鍵を置かない。
for name in good other; do
	openssl req -new -x509 -newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes -days 1 -subj /CN=keycore.test -addext subjectAltName=DNS:keycore.test -keyout "$work/$name.key" -out "$work/$name.crt"
done
for cxx in g++ clang++; do
	for test in manager_tls_mbedtls manager_lwip_https_mbedtls; do
		"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/auth/transport" -I"$root/keycore/platform/rp2040" -I"$root/keycore/include" -I"$root/tests/fake_lwip" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$MBEDTLS_LIB_DIR/libmbedtls.a" "$MBEDTLS_LIB_DIR/libmbedx509.a" "$MBEDTLS_LIB_DIR/libmbedcrypto.a" -o "$work/test"
		"$work/test" "$work/good.crt" "$work/good.key" "$work/other.crt" "$work/other.key"
	done
done
printf 'NOT RUN: real lwIP, product TLS configuration, ARM, USB and hardware tests\n'
