#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
nkro=${KEYCORE_SS44_NKRO_PREVIEW:-0}
case "$nkro" in 0) suffix= ;; 1) suffix=-nkro ;; *) exit 2 ;; esac
combo_macro=${KEYCORE_SS44_COMBO_MACRO_PREVIEW:-0}
case "$combo_macro" in 0) ;; 1) suffix="$suffix-combo-macro" ;; *) exit 2 ;; esac
interpret=${KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW:-0}
case "$interpret" in 0) ;; 1) suffix="$suffix-one-shot-override" ;; *) exit 2 ;; esac
compact=${KEYCORE_SS44_COMPACT_HISTORY_PREVIEW:-0}
case "$compact" in 0) ;; 1) suffix="$suffix-compact-history" ;; *) exit 2 ;; esac
stack_eval=${KEYCORE_RUNTIME_STACK_EVALUATION:-0}
case "$stack_eval" in 0) ;; 1) suffix="$suffix-stack16-8" ;; *) exit 2 ;; esac
# 出力ファイルを消去する前に、凍結済みの指定を拒否する。
if [ "${KEYCORE_RUNTIME_MEMORY_EVALUATION:-0}" != 0 ] || [ "${KEYCORE_RUNTIME_HEAP_BUDGET_BYTES+x}" = x ] ||
	[ "${KEYCORE_ENTROPY_EXPERIMENTAL_ROSC:-0}" != 0 ]; then
	printf 'SS44 RP2040-specific evaluation is frozen (0118)\n' >&2
	exit 2
fi
out="$root/build/external-waveshare_rp2040_zero-integrated-unified$suffix-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm"
# 同一構成の別ビルドが検査中の成果物を削除・上書きしないよう、出力ディレクトリをロックする。
command -v flock >/dev/null 2>&1 || { printf 'SS44 build requires flock (util-linux)\n' >&2; exit 1; }
mkdir -p "$out"
exec 9<"$out"
flock -n -x 9 || { printf 'Another SS44 build is using this output directory: %s\n' "$out" >&2; exit 1; }
# 親リポジトリのHEADをKeyCoreの生成元として記録しない。
current_revision(){
	[ "$(git -C "$root" rev-parse --show-toplevel 2>/dev/null)" = "$root" ] || return 1
	git -C "$root" rev-parse --verify HEAD 2>/dev/null
}
# ソースアーカイブでも子ビルドの事前検査を実行する。
revision=$(current_revision) || revision=
# 前回のUF2/manifestを現在の生成元で誤って再認証しない。
rm -f "$out/keycore-commit.txt" "$out/SHA256SUMS" "$out/pico_fido.uf2" "$out/history48-manifest.json"
# 初期統合版の既存48KiB配置と物理承認を維持し、左右共通UF2を生成する。
env KEYCORE_BOARD_DIR="$root/keyboards/ss44" KEYCORE_PICO_BOARD=waveshare_rp2040_zero \
	KEYCORE_SS44_UNIFIED=1 KEYCORE_SS44_NKRO_PREVIEW="$nkro" KEYCORE_SS44_COMBO_MACRO_PREVIEW="$combo_macro" KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW="$interpret" KEYCORE_SS44_COMPACT_HISTORY_PREVIEW="$compact" KEYCORE_RESERVE_KEYMAP_FLASH=1 KEYCORE_SPLIT_RAW_EVIDENCE=1 \
	KEYCORE_EXTERNAL_RAM_CONFIG=1 KEYCORE_EXTERNAL_FLASH_RESTORE=1 \
	KEYCORE_SS44_APPROVAL_SAVE_PREVIEW=1 KEYCORE_SS44_TAP_DANCE_PREVIEW=1 KEYCORE_SS44_HISTORY48_PREVIEW=1 \
	KEYCORE_SS44_FIDO_LOCAL_PRESENCE=1 KEYCORE_SS44_FIDO_PRESENCE_MODE=hold KEYCORE_SS44_FIDO_PRESENCE_KEYS=1048576 KEYCORE_SS44_FIDO_PRESENCE_HOLD_MS=1000 \
	KEYCORE_SS44_FIDO_INPUT_POLICY=suppress KEYCORE_SS44_FIDO_NOTICE_STYLE=rgb KEYCORE_SS44_CONFIG_APPROVAL_SOURCE=matrix KEYCORE_SS44_CONFIG_APPROVAL_STYLE=operation \
	KEYCORE_SS44_CONFIG_NOTICE=rgb KEYCORE_SS44_MANAGER_NCM_PREVIEW=1 KEYCORE_ENTROPY_EXPERIMENTAL_ROSC=0 \
	KEYCORE_MANAGER_NCM_PREVIEW=0 KEYCORE_MANAGER_NCM_AUTO_START=0 KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC=0 \
	KEYCORE_EXPERIMENTAL_RESERVED_PORT=0 KEYCORE_EXPERIMENTAL_USB_COMPLETION=0 KEYCORE_EXPERIMENTAL_SAVE_WRITE=0 \
	sh "$root/scripts/build-auth.sh" integrated
if [ "$compact" = 1 ]; then
	python3 "$root/scripts/reserve-keymap-flash.py" verify-history48-update --compact-history "$out/pico_fido.uf2" "$out/history48-manifest.json"
else
	python3 "$root/scripts/reserve-keymap-flash.py" verify-history48-update "$out/pico_fido.uf2" "$out/history48-manifest.json"
fi
[ -n "$revision" ] || { printf 'Missing KeyCore build revision\n' >&2; exit 1; }
[ "$(current_revision)" = "$revision" ] || { printf 'KeyCore revision changed during build\n' >&2; exit 1; }
(cd "$out" && sha256sum pico_fido.uf2 > SHA256SUMS && cat SHA256SUMS)
printf '%s\n' "$revision" > "$out/keycore-commit.txt"
