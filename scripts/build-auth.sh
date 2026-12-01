#!/bin/sh
set -eu

# プロジェクトのルートを取得する。
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
mode=${1:-baseline}
case "$mode" in
	baseline) set -- ;;
	minimal) set -- -DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF ;;
	*) printf 'Usage: %s [baseline|minimal]\n' "$0" >&2; exit 2 ;;
esac

# 上流のチェックアウトと必要なツールを確認する。
: "${PICO_FIDO_DIR:?Set PICO_FIDO_DIR to the Pico Fido checkout}"
: "${PICO_SDK_PATH:?Set PICO_SDK_PATH to the Pico SDK checkout}"
for cmd in git cmake ninja arm-none-eabi-gcc; do
	command -v "$cmd" >/dev/null 2>&1 || { printf 'Missing tool: %s\n' "$cmd" >&2; exit 1; }
done
PICO_FIDO_DIR=$(CDPATH= cd -- "$PICO_FIDO_DIR" && pwd)
PICO_SDK_PATH=$(CDPATH= cd -- "$PICO_SDK_PATH" && pwd)
export PICO_SDK_PATH
build="$root/build/pico-$mode"
mkdir -p "$build"

# 実際の取得版とローカル変更の有無を記録する。
{
	for repo in "$PICO_FIDO_DIR" "$PICO_SDK_PATH"; do
		printf '\n%s\n' "$repo"
		git -C "$repo" rev-parse HEAD
		git -C "$repo" status --short
		git -C "$repo" submodule status --recursive
	done
	arm-none-eabi-gcc --version
	cmake --version
	ninja --version
} > "$build/source-revisions.txt"

# Pico 1向けにビルドする。機能縮小版は独立したビルドディレクトリを用いる。
cmake -S "$PICO_FIDO_DIR" -B "$build" -G Ninja -DPICO_BOARD=pico -DCMAKE_BUILD_TYPE=Release -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF -DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF "$@"
cmake --build "$build"
[ -s "$build/pico_fido.uf2" ] || { printf 'UF2 not found\n' >&2; exit 1; }
printf 'UF2: %s/pico_fido.uf2\n' "$build"
