#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${PICO_FIDO_DIR:?Set PICO_FIDO_DIR to the pinned public upstream source}"
keys=$(CDPATH= cd -- "$PICO_FIDO_DIR/pico-keys-sdk" && pwd)
mbedtls="$keys/third-party/mbedtls"
config="$keys/config/mbedtls_config.h"
# 公開ソースの固定ツリーと実際に使用するSDK設定を検査する。
python3 - "$root" "$keys" <<'PY'
import runpy
from pathlib import Path
import sys
root, keys = map(Path, sys.argv[1:])
tree_hash = runpy.run_path(str(root/'scripts/verify-upstream-archive.py'))['tree_hash']
mbedtls = keys/'third-party/mbedtls'
for path, expected, links, excluded in (
	(keys, 'a543412d9d98d47242d7ebb451afd15881569614', {}, ('third-party/mbedtls','third-party/tinycbor')),
	(mbedtls, '3a13c7bc778b6cb79a839bab2dfe5b01883f32ca', {'framework':'dde0c4a0e448a0552f18817dcea633bb851fd288'}, ('.picokeys_dep_source',)),
	(mbedtls/'framework', '50e13842aeec74b4164df86fdfcfe4827aff6b13', {}, ()),
):
	if tree_hash(path, links, excluded) != expected:
		raise SystemExit('Unexpected upstream tree: '+str(path))
PY
work=$(mktemp -d)
trap 'rm -rf "$work"' 0 HUP INT TERM
# ARM固有の割当器は使用せず、同じSDK設定の暗号ライブラリ全体を計装したホスト試験にする。
# CMakeによる生成ファイルを固定版の原本に残さない。
flags='-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie'
for cc in gcc clang; do
	case "$cc" in gcc) cxx=g++ ;; clang) cxx=clang++ ;; esac
	cp -R "$mbedtls" "$work/$cc-source"
	cmake -S "$work/$cc-source" -B "$work/$cc" -G Ninja -DCMAKE_C_COMPILER="$cc" -DCMAKE_BUILD_TYPE=Debug -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DMBEDTLS_CONFIG_FILE="$config" -DCMAKE_C_FLAGS="$flags" -DCMAKE_EXE_LINKER_FLAGS=-no-pie
	cmake --build "$work/$cc" --target mbedcrypto
	"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -g $flags -no-pie "-DMBEDTLS_CONFIG_FILE=\"$config\"" -I"$work/$cc-source/include" "$root/tests/runtime_mbedtls_oom.cpp" "$work/$cc/library/libmbedcrypto.a" -Wl,--wrap=calloc -o "$work/test"
	ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}detect_leaks=1" UBSAN_OPTIONS="${UBSAN_OPTIONS:+$UBSAN_OPTIONS:}halt_on_error=1" "$work/test"
done
