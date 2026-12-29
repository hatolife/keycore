#!/bin/sh
# 0120。4 MiB Pico 2の試験専用。通常の配布・保存用構成に混ぜない。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
case "${1:-}" in
	minimal|integrated) mode=$1 ;;
	*) printf 'Usage: sh scripts/build-pico2.sh minimal|integrated\n' >&2; exit 2 ;;
esac
if [ "$#" != 1 ] || [ -n "${SECURE_BOOT_PKEY:-}" ] || [ -n "${KEYCORE_BOARD_DIR:-}" ] ||
	[ "${PICO_BOARD:-pico2}" != pico2 ] || [ "${PICO_PLATFORM:-rp2350-arm-s}" != rp2350-arm-s ] ||
	[ "${KEYCORE_PICO_BOARD:-pico2}" != pico2 ] || [ "${KEYCORE_ENTROPY_EXPERIMENTAL_ROSC:-0}" != 0 ] ||
	[ "${KEYCORE_PICO_FIDO_LOCAL_PRESENCE:-0}" != 0 ] || [ "${KEYCORE_SS44_MANAGER_NCM_PREVIEW:-0}" != 0 ] || \
	[ "${KEYCORE_MANAGER_NCM_PREVIEW:-0}" != 0 ] || [ "${KEYCORE_RESERVE_KEYMAP_FLASH:-0}" != 0 ]; then
	printf 'Pico 2 evaluation requires isolated, unsigned Arm firmware\n' >&2
	exit 2
fi
cd "$root"
PICO_FIDO_DIR=$(CDPATH= cd -- "${PICO_FIDO_DIR:-third_party/local/pico-fido}" && pwd)
PICO_SDK_PATH=$(CDPATH= cd -- "${PICO_SDK_PATH:-third_party/local/pico-sdk}" && pwd)
export PICO_SDK_PATH
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$PICO_FIDO_DIR" "$PICO_FIDO_REV"
verify_upstream_checkout "$PICO_FIDO_DIR/pico-keys-sdk" "$PICO_KEYS_REV"
verify_upstream_checkout "$PICO_SDK_PATH" "$PICO_SDK_REV"
verify_upstream_checkout "$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls" "$MBEDTLS_REV"
verify_upstream_checkout "$PICO_FIDO_DIR/pico-keys-sdk/third-party/tinycbor" "$TINYCBOR_REV"
verify_upstream_checkout "$PICO_SDK_PATH/lib/tinyusb" "$TINYUSB_REV"
verify_upstream_checkout third_party/local/picotool "$PICOTOOL_REV"
python3 scripts/verify-upstream-archive.py --fido "$PICO_FIDO_DIR" --sdk "$PICO_SDK_PATH" --picotool third_party/local/picotool
# setupで生成した固定版を使う。SDKからの再取得は不要。
[ -x build/picotool-install/bin/picotool ] && [ -x build/pioasm-install/bin/pioasm ] || {
	printf 'Run sh scripts/build-wsl.sh setup first\n' >&2; exit 1;
}
export CMAKE_PREFIX_PATH="$root/build/picotool-install:$root/build/pioasm-install"
export PATH="$root/build/picotool-install/bin:$root/build/pioasm-install/bin:$PATH"
picotool version | grep -Eq '^picotool v2\.1\.1 ' || { printf 'Unexpected picotool version\n' >&2; exit 1; }
export CMAKE_POLICY_VERSION_MINIMUM=3.5
unset PICOTOOL_FORCE_FETCH_FROM_GIT PICOTOOL_FETCH_FROM_GIT_PATH
run=$(mktemp -d "$root/build/pico2-$mode.XXXXXX")
stage="$run/source"
build="$run/output"
python3 scripts/prepare-firmware.py "$PICO_FIDO_DIR" "$stage" "$mode"
python3 scripts/stage-entropy.py "$stage"
python3 scripts/stage-runtime-oom.py "$stage" --recoverable
python3 scripts/stage-runtime-tinycbor.py "$stage"
python3 scripts/stage_pico2.py "$stage"
python3 scripts/reserve-runtime-stack.py --pico2 "$PICO_SDK_PATH/src/rp2_common/pico_crt0/rp2350/memmap_default.ld" "$run/stack.ld"
flags='-DPICO_STACK_SIZE=8192 -DPICO_CORE1_STACK_SIZE=16384'
# 作業コピーの名前と日時で同じUF2の内容が変わらないようにする。
: "${SOURCE_DATE_EPOCH:=$(git log -1 --format=%ct -- keycore scripts)}"
case "$SOURCE_DATE_EPOCH" in ''|*[!0-9]*) printf 'Invalid SOURCE_DATE_EPOCH\n' >&2; exit 2 ;; esac
export SOURCE_DATE_EPOCH
flags="$flags \"-ffile-prefix-map=$root=keycore\" \"-ffile-prefix-map=$PICO_SDK_PATH=pico-sdk\" \"-ffile-prefix-map=$run=evaluation\""
export CFLAGS="$flags -fstack-usage" CXXFLAGS="$flags -fstack-usage" ASMFLAGS="$flags"
cmake -S "$stage" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	-DPICO_BOARD=pico2 -DPICO_PLATFORM=rp2350-arm-s -DPICO_TINYUSB_PATH="$PICO_SDK_PATH/lib/tinyusb" \
	-DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF -DFORCE_BUTTON_WAIT=ON -DDEBUG_APDU=0 \
	-DENABLE_EDDSA=OFF -DENABLE_PQC=OFF -DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF \
	-DKEYCORE_ROOT="$root/keycore" -DKEYCORE_RUNTIME_LINKER="$run/stack.ld"
cmake --build "$build"
arm-none-eabi-nm -n "$build/pico_fido.elf" > "$run/firmware.nm"
python3 scripts/check_rp2350_ram.py "$run/firmware.nm" --minimum 32768 8192 16384
python3 scripts/stack-usage.py "$build" --output "$run/stack-usage.json"
python3 scripts/check_pico2.py "$run" "$mode"
# 全検査に合格した組だけを一意の場所にまとめる。通常版にも他の試行にも上書きしない。
out="$run/verified"
mkdir "$out"
cp "$build/pico_fido.elf" "$build/pico_fido.uf2" "$run/report.json" "$run/firmware.nm" "$run/stack-usage.json" "$out/"
(
	cd "$out"
	{
		printf 'Pico 2 4 MiB, %s, UNSIGNED EVALUATION ONLY. No OTP key protection. Test credentials only.\n' "$mode"
		printf 'SOURCE_DATE_EPOCH=%s\n' "$SOURCE_DATE_EPOCH"
		arm-none-eabi-gcc --version | head -1
		picotool version
		picotool info -a pico_fido.uf2
	} > evaluation.txt
	sha256sum pico_fido.elf pico_fido.uf2 report.json firmware.nm stack-usage.json evaluation.txt > SHA256SUMS
	sha256sum -c SHA256SUMS
)
printf 'Pico 2 evaluation only (no OTP protection): %s\n' "$out"
