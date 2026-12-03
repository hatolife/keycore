#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
base="$root/third_party/local"
mkdir -p "$base"

# 既存の作業ツリーを変更せず、指定コミットだけを取得する。
checkout(){
	url=$1
	rev=$2
	dest=$3
	if [ ! -e "$dest" ]; then
		git clone --no-checkout "$url" "$dest"
		git -C "$dest" checkout --detach "$rev"
	fi
	[ "$(git -C "$dest" rev-parse HEAD)" = "$rev" ] || { printf 'Unexpected revision: %s\n' "$dest" >&2; exit 1; }
	[ -z "$(git -C "$dest" status --porcelain --untracked-files=no --ignore-submodules=untracked)" ] || { printf 'Modified checkout: %s\n' "$dest" >&2; exit 1; }
	git -C "$dest" submodule update --init --recursive
	verify_upstream_checkout "$dest" "$rev"
}
checkout https://github.com/polhenarejos/pico-fido.git "$PICO_FIDO_REV" "$base/pico-fido"
[ "$(git -C "$base/pico-fido/pico-keys-sdk" rev-parse HEAD)" = "$PICO_KEYS_REV" ]
checkout https://github.com/raspberrypi/pico-sdk.git "$PICO_SDK_REV" "$base/pico-sdk"
verify_upstream_checkout "$base/pico-sdk/lib/tinyusb" "$TINYUSB_REV"
checkout https://github.com/raspberrypi/picotool.git "$PICOTOOL_REV" "$base/picotool"

# 上流CMakeの依存マーカーも用意し、タグの再取得を避ける。
deps="$base/pico-fido/pico-keys-sdk/third-party"
mkdir -p "$deps"
checkout https://github.com/Mbed-TLS/mbedtls.git "$MBEDTLS_REV" "$deps/mbedtls"
printf 'REPO=https://github.com/Mbed-TLS/mbedtls.git\nREF=v3.6.7\n' > "$deps/mbedtls/.picokeys_dep_source"
checkout https://github.com/intel/tinycbor.git "$TINYCBOR_REV" "$deps/tinycbor"
printf 'REPO=https://github.com/intel/tinycbor.git\nREF=v0.6.1\n' > "$deps/tinycbor/.picokeys_dep_source"
