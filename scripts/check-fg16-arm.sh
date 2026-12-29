#!/bin/sh
# 製品や0124にデバイス操作を含めない。呼出し元のないRAMリンク検査だけを行う。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
if [ "$#" != 1 ] || [ -n "${PICO_BOARD_HEADER_DIRS:-}" ] || [ -n "${PICO_BOARD_CMAKE_DIRS:-}" ]; then
	printf 'Usage: sh scripts/check-fg16-arm.sh build/pico2-<mode>.<id>\n' >&2; exit 2
fi
evaluation=$(CDPATH= cd -- "$1" && pwd)
(cd "$evaluation/verified" && sha256sum -c SHA256SUMS)
. "$root/scripts/rp2350-build-env.sh"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
set --
symbols='keycore_se050_bus_probe keycore_isolation_probe mbedtls_platform_zeroize'
if [ -n "${NXP_PLUG_TRUST_DIR:-}" ]; then
	python3 scripts/stage_nxp_t1.py "$NXP_PLUG_TRUST_DIR" "$work/nxp-stage"
	set -- "-DNXP_SOURCE=$work/nxp-stage"
	symbols="$symbols keycore_se050_t1_probe axI2CRead axI2CWrite phNxpEseProto7816_Transceive"
fi
cmake "$@" -S tests/fg16 -B "$work" -G Ninja -DCMAKE_BUILD_TYPE=Release -DEVALUATION="$evaluation" \
	-DPICO_BOARD=rp2350ss_fg16 -DPICO_PLATFORM=rp2350-arm-s -DPICO_TINYUSB_PATH="$PICO_SDK_PATH/lib/tinyusb"
cmake --build "$work"
arm-none-eabi-nm "$work/probe.elf" > "$work/symbols"
for symbol in $symbols; do
	grep -q " T $symbol$" "$work/symbols" || { printf 'Missing %s\n' "$symbol" >&2; exit 1; }
done
if grep -Eq ' T (tud_|otp_|nxLog|axI2CWriteRead|i2c_.*blocking|flash_range_|multicore_launch_)' "$work/symbols"; then
	printf 'Unexpected dependency in probe\n' >&2; exit 1
fi
if [ -n "${NXP_PLUG_TRUST_DIR:-}" ]; then
	arm-none-eabi-nm -u "$work/nxp/libnxp_t1.a" > "$work/references"
	if grep -Eq ' U (malloc|calloc|free|realloc|printf|puts|nxLog|vprintf|fprintf|__assert_func|__gxx_personality|__cxa_throw)' "$work/references"; then
		printf 'Unexpected diagnostic or allocator dependency in NXP transport\n' >&2; exit 1
	fi
fi
arm-none-eabi-size "$work/CMakeFiles/probe.dir/link.cpp.o" "$work/probe.elf"
python3 scripts/stack-usage.py "$work" --output "$work/frames.json"
