#!/bin/sh
# FG16全長版の入力試験のみ。左右を同一の依存とビルド条件で生成する。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
if [ "$#" != 0 ] || [ -n "${SECURE_BOOT_PKEY:-}" ] || [ -n "${KEYCORE_BOARD_DIR:-}" ] ||
	[ "${PICO_BOARD:-rp2350ss_fg16}" != rp2350ss_fg16 ] || [ "${PICO_PLATFORM:-rp2350-arm-s}" != rp2350-arm-s ] ||
	[ -n "${PICO_BOARD_HEADER_DIRS:-}" ] || [ -n "${PICO_BOARD_CMAKE_DIRS:-}" ] ||
	[ -n "${PICO_CONFIG_HEADER_FILES:-}" ] || [ -n "${PICO_FLASH_SIZE_BYTES:-}" ]; then
	printf 'Expected isolated SSS44 FG16 input evaluation with no arguments\n' >&2
	exit 2
fi
. "$root/scripts/rp2350-build-env.sh"
run=$(mktemp -d "$root/build/sss44-input.XXXXXX")
build="$run/output"
: "${SOURCE_DATE_EPOCH:=$(git log -1 --format=%ct -- keycore scripts)}"
case "$SOURCE_DATE_EPOCH" in ''|*[!0-9]*) printf 'Invalid SOURCE_DATE_EPOCH\n' >&2; exit 2 ;; esac
export SOURCE_DATE_EPOCH
flags="\"-ffile-prefix-map=$root=keycore\" \"-ffile-prefix-map=$PICO_SDK_PATH=pico-sdk\" \"-ffile-prefix-map=$run=evaluation\""
export CFLAGS="$flags -fstack-usage" CXXFLAGS="$flags -fstack-usage" ASMFLAGS="$flags"
cmake -S keycore/examples/sss44 -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	-DPICO_BOARD=rp2350ss_fg16 -DPICO_PLATFORM=rp2350-arm-s -DPICO_TINYUSB_PATH="$PICO_SDK_PATH/lib/tinyusb"
cmake --build "$build"
for side in left right; do
	cpu="sss44_$side"
	arm-none-eabi-nm -n "$build/$cpu.elf" > "$run/$cpu.nm"
	python3 scripts/stack-usage.py "$build/CMakeFiles/$cpu.dir" --output "$run/$cpu-frames.json"
	python3 scripts/check_sss44.py "$run" "$side"
done
out="$run/verified"
mkdir "$out"
cp "$build"/sss44_*.elf "$build"/sss44_*.uf2 "$run"/*.json "$run"/*.nm "$out/"
(
	cd "$out"
	{
		printf 'SSS44 FG16 A4 16 MiB, UNSIGNED INPUT TEST ONLY. Left USB only. Never insert TRRS under power.\n'
		printf 'SOURCE_DATE_EPOCH=%s\n' "$SOURCE_DATE_EPOCH"
		arm-none-eabi-gcc --version | head -1
		picotool version
		for side in left right; do picotool info -a "sss44_$side.uf2"; done
	} > evaluation.txt
	sha256sum sss44_* evaluation.txt > SHA256SUMS
	sha256sum -c SHA256SUMS
)
printf 'SSS44 input evaluation only: %s\n' "$out"
