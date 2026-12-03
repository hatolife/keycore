#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${PICO_FIDO_DIR:?Set PICO_FIDO_DIR to the pinned public upstream source}"
PICO_FIDO_DIR=$(CDPATH= cd -- "$PICO_FIDO_DIR" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
config=pico-keys-sdk/config/mbedtls_config.h
cp "$PICO_FIDO_DIR/$config" "$work/original.h"
# 製品パッチと隔離乱数パッチの合成、および実機用設定でのCTR_DRBGシンボル生成を検査する。
for mode in minimal integrated; do
	stage="$work/$mode"
	python3 "$root/scripts/prepare-firmware.py" "$PICO_FIDO_DIR" "$stage" "$mode"
	python3 "$root/scripts/stage-entropy.py" "$stage"
	mbedtls="$stage/pico-keys-sdk/third-party/mbedtls"
	for compiler in gcc clang; do
		"$compiler" -std=c11 -I"$mbedtls/include" -I"$mbedtls/library" "-DMBEDTLS_CONFIG_FILE=\"$stage/$config\"" -c "$mbedtls/library/ctr_drbg.c" -o "$work/ctr_drbg.o"
		nm --defined-only "$work/ctr_drbg.o" > "$work/symbols"
		for symbol in init free seed reseed random update set_entropy_len set_nonce_len set_reseed_interval; do
			grep -q " T mbedtls_ctr_drbg_$symbol\$" "$work/symbols"
		done
		printf 'PASS: %s %s staged CTR_DRBG symbols\n' "$mode" "$compiler"
	done
done
# 上流設定ファイルを変更していないことを確認する。
cmp "$work/original.h" "$PICO_FIDO_DIR/$config"
printf 'NOT RUN: ARM link, CTAP end-to-end, hardware entropy evaluation\n'
