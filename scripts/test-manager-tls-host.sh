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
if [ "${KEYCORE_RP2350_VAULT_TEST:-0}" = 1 ] && [ -z "${LWIP_DIR:-}" ]; then
	printf 'LWIP_DIR required for RP2350 vault evaluation\n' >&2
	exit 1
fi
# 実lwIP試験は指定された固定版チェックアウトだけで行う。
if [ -n "${LWIP_DIR:-}" ]; then
	LWIP_DIR=$(CDPATH= cd -- "$LWIP_DIR" && pwd)
	verify_upstream_checkout "$LWIP_DIR" "$LWIP_REV"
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
# 相互TLS試験も毎回新しいCA・証明書で実行する。
python3 - "$root/tests/test_manager_paired_tls_candidate.py" "$work" <<'PYTHON'
import runpy
import sys
from pathlib import Path
m = runpy.run_path(sys.argv[1])
root = Path(sys.argv[2])
for ca in ('ca', 'other-ca'):
	m['generate_ca'](root, ca)
for name, ca in (('server', 'ca'), ('registered', 'ca'), ('unknown', 'ca'), ('foreign', 'other-ca')):
	m['generate_leaf'](root, name, ca, name == 'server')
PYTHON
for cxx in g++ clang++; do
	for test in manager_client_time manager_client_exchange manager_client_unlock manager_client_anchored_registry; do
		"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_VAULT_TEST_MBEDTLS=1 -I"$root/keycore/include" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$MBEDTLS_LIB_DIR/libmbedcrypto.a" -o "$work/test"
		"$work/test"
	done
	for test in manager_tls_mbedtls manager_lwip_https_mbedtls; do
		set --
		if [ "$test" = manager_lwip_https_mbedtls ]; then
			set -- -DKEYCORE_OATH_TOTP=1 -DSS44_LOCAL_CAPTURE_PREVIEW=1 -DSS44_TAP_DANCE_PREVIEW=1 -I"$root/keycore/auth" -I"$root/keyboards/ss44"
			for module in debounce keyboard_hid layer layer_tap matrix mod_tap split tap_hold tap_dance; do set -- "$@" "-I$root/keycore/modules/$module"; done
		fi
		"$cxx" "$@" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/auth/transport" -I"$root/keycore/auth/secret" -I"$root/keycore/auth/oath" -I"$root/keycore/modules/storage_journal" -I"$root/keycore/modules/configuration" -I"$root/keycore/modules/dynamic_keymap" -I"$root/keycore/platform/rp2040" -I"$root/keycore/include" -I"$root/tests/fake_lwip" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$MBEDTLS_LIB_DIR/libmbedtls.a" "$MBEDTLS_LIB_DIR/libmbedx509.a" "$MBEDTLS_LIB_DIR/libmbedcrypto.a" -o "$work/test"
		set -- "$work/good.crt" "$work/good.key" "$work/other.crt" "$work/other.key"
		if [ "$test" = manager_tls_mbedtls ]; then
			set -- "$@" "$work"
			"$work/test" --public-registration "$work/good.crt" "$work/good.key" > "$work/public-registration"
			python3 "$root/tests/test_manager_device_trust.py" --native "$work/good.crt" "$work/public-registration"
		elif [ -n "${KEYCORE_CHROMIUM:-}" ]; then
			python3 "$root/tests/test_manager_change_browser.py" "$work/test" "$work/good.crt" "$work/good.key"
		fi
		"$work/test" "$@"
	done
done
if [ -n "${LWIP_DIR:-}" ]; then
	for cxx in g++ clang++; do
		case "$cxx" in g++) cc=gcc ;; clang++) cc=clang ;; esac
		set --
		if [ "${KEYCORE_RP2350_VAULT_TEST:-0}" = 1 ]; then set -- -DKEYCORE_RP2350_VAULT_TEST=1; fi
		objects="$work/lwip-$cc"
		mkdir -p "$objects"
		# 上流lwIP本体も同じコンパイラとサニタイザで計装する。
		for source in "$LWIP_DIR"/src/core/*.c "$LWIP_DIR"/src/core/ipv4/*.c "$LWIP_DIR"/src/netif/ethernet.c; do
			"$cc" -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I"$root/tests/lwip_host" -I"$LWIP_DIR/src/include" -c "$source" -o "$objects/$(basename "$source" .c).o"
		done
		"$cxx" "$@" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/auth/transport" -I"$root/keycore/auth/secret" -I"$root/keycore/platform/rp2040" -I"$root/keycore/include" -I"$root/tests/lwip_host" -I"$LWIP_DIR/src/include" -I"$MBEDTLS_DIR/include" "$root/tests/manager_lwip_real.cpp" "$objects"/*.o "$MBEDTLS_LIB_DIR/libmbedtls.a" "$MBEDTLS_LIB_DIR/libmbedx509.a" "$MBEDTLS_LIB_DIR/libmbedcrypto.a" -o "$work/test"
		set -- "$work/test" "$work/good.crt" "$work/good.key" "$work/other.crt" "$work/other.key" "$work"
		if [ "${KEYCORE_RP2350_VAULT_TEST:-0}" = 1 ]; then
			python3 "$root/tests/device_keys_vectors.py" | "$@"
		else
			"$@"
		fi
	done
else
	printf 'SKIP: real lwIP loopback (set LWIP_DIR)\n'
fi
printf 'NOT RUN: product TLS configuration, ARM, USB and hardware tests\n'
