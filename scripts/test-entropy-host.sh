#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned public upstream Mbed TLS source}"
MBEDTLS_DIR=$(CDPATH= cd -- "$MBEDTLS_DIR" && pwd)
# ホスト試験専用の一時ファイルだけを生成する。
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for compiler in gcc clang; do
	case "$compiler" in gcc) cxx=g++ ;; clang) cxx=clang++ ;; esac
	for source in sha256 platform_util; do
		"$compiler" -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR/library" -c "$MBEDTLS_DIR/library/$source.c" -o "$work/$source.o"
	done
	for test in timing_entropy secret_buffer entropy_release; do
		"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/auth/entropy" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$work/sha256.o" "$work/platform_util.o" -o "$work/test"
		"$work/test"
	done
	# 実Picoキーボード処理に固定版SHA256と模擬GPIO/USBを接続する。
	set --
	for module in debounce keyboard_hid layer tap_hold mod_tap layer_tap dynamic_keymap configuration; do
		set -- "$@" -I"$root/keycore/modules/$module"
	done
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_ENTROPY_EXPERIMENTAL_ROSC=1 -I"$root/tests/fake" -I"$root/keycore/auth" -I"$root/keycore/include" -I"$MBEDTLS_DIR/include" "$@" "$root/tests/pico_entropy_capture.cpp" "$root/keycore/examples/pico/keyboard.cpp" "$root/keycore/auth/usb_generation.cpp" "$work/sha256.o" "$work/platform_util.o" -o "$work/pico-capture"
	"$work/pico-capture"

	# SS44の実マスターに固定版SHA256と模擬分割通信を接続する。
	set -- "$@" -I"$root/keycore/modules/matrix" -I"$root/keycore/modules/split"
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_ENTROPY_EXPERIMENTAL_ROSC=1 -DSS44_SPLIT_RAW_EVIDENCE=1 -I"$root/keyboards/ss44/fake_ram" -I"$root/keyboards/ss44/fake" -I"$root/keycore/auth" -I"$root/keycore/include" -I"$MBEDTLS_DIR/include" "$@" "$root/keyboards/ss44/test_entropy_master.cpp" "$root/keyboards/ss44/master.cpp" "$work/sha256.o" "$work/platform_util.o" -o "$work/ss44-capture"
	"$work/ss44-capture"
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/include" -I"$root/keycore/auth/entropy" "$root/tests/manager_entropy_supplement_route.cpp" -o "$work/manager-supplement"
	"$work/manager-supplement"
	# ホストの最適化済みバイナリで消去呼出しが残ることを検査する。
	"$compiler" -std=c11 -O2 -I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR/library" -c "$MBEDTLS_DIR/library/platform_util.c" -o "$work/zero.o"
	"$cxx" -std=c++14 -O2 -Wall -Wextra -Werror -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/secret_buffer.cpp" "$work/zero.o" -o "$work/release"
	"$work/release"
	objdump -d "$work/release" > "$work/disassembly"
	sed -n '/<destroy_secret>:/,/^$/p' "$work/disassembly" | grep 'mbedtls_platform_zeroize'
done
