#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
mode=${1:-baseline}
case "$mode" in
	baseline) set -- ;;
	minimal|integrated) set -- -DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF -DFORCE_BUTTON_WAIT=ON -DDEBUG_APDU=0 ;;
	*) printf 'Usage: %s [baseline|minimal|integrated]\n' "$0" >&2; exit 2 ;;
esac
: "${PICO_FIDO_DIR:?Set PICO_FIDO_DIR to the Pico Fido checkout}"
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to the Pico SDK checkout}"
for cmd in git cmake ninja arm-none-eabi-gcc python3; do
	command -v "$cmd" >/dev/null 2>&1 || { printf 'Missing tool: %s\n' "$cmd" >&2; exit 1; }
done
PICO_FIDO_DIR=$(CDPATH= cd -- "$PICO_FIDO_DIR" && pwd)
PICO_SDK_PATH=$(CDPATH= cd -- "$PICO_SDK_PATH" && pwd)
export PICO_SDK_PATH
. "$root/scripts/upstream-lock.sh"
# 固定した上流コードにだけ変更を適用する。
verify(){
	[ "$(git -C "$1" rev-parse HEAD)" = "$2" ] || { printf 'Unexpected revision: %s\n' "$1" >&2; exit 1; }
	[ -z "$(git -C "$1" status --porcelain --untracked-files=no --ignore-submodules=untracked)" ] || { printf 'Modified checkout: %s\n' "$1" >&2; exit 1; }
}
verify "$PICO_FIDO_DIR" "$PICO_FIDO_REV"
verify "$PICO_FIDO_DIR/pico-keys-sdk" "$PICO_KEYS_REV"
verify "$PICO_SDK_PATH" "$PICO_SDK_REV"
verify "$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls" "$MBEDTLS_REV"
verify "$PICO_FIDO_DIR/pico-keys-sdk/third-party/tinycbor" "$TINYCBOR_REV"
# 前回のCMakeキャッシュや生成物を再利用しない。
mkdir -p "$root/build"
run=$(mktemp -d "$root/build/pico-$mode.XXXXXX")
build="$run/output"
source="$PICO_FIDO_DIR"
if [ "$mode" != baseline ]; then
	source="$run/source"
	python3 "$root/scripts/prepare-firmware.py" "$PICO_FIDO_DIR" "$source" "$mode"
fi
cmake -S "$source" -B "$build" -G Ninja -DPICO_BOARD=pico -DCMAKE_BUILD_TYPE=Release -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF -DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF -DKEYCORE_ROOT="$root" "$@"
cmake --build "$build"
[ -s "$build/pico_fido.uf2" ] || { printf 'UF2 not found\n' >&2; exit 1; }
out="$root/build/pico-$mode"
mkdir -p "$out"
{
	for repo in "$PICO_FIDO_DIR" "$PICO_FIDO_DIR/pico-keys-sdk" "$PICO_SDK_PATH" "$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls" "$PICO_FIDO_DIR/pico-keys-sdk/third-party/tinycbor"; do
		printf '\n%s\n' "$repo"
		git -C "$repo" rev-parse HEAD
		git -C "$repo" submodule status --recursive
	done
	arm-none-eabi-gcc --version
	cmake --version
	ninja --version
} > "$out/source-revisions.txt"
cp "$build/pico_fido.uf2" "$out/pico_fido.uf2"
printf 'UF2: %s/pico_fido.uf2\n' "$out"
