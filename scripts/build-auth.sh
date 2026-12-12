#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
mode=${1:-baseline}
case "$mode" in
	baseline) set -- ;;
	minimal|integrated) set -- -DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF -DFORCE_BUTTON_WAIT=ON -DDEBUG_APDU=0 ;;
	*) printf 'Usage: %s [baseline|minimal|integrated]\n' "$0" >&2; exit 2 ;;
esac
board=pico
name="pico-$mode"
# 外部ボードは通常のPico試作版とは別の出力先にする。
if [ -n "${KEYCORE_BOARD_DIR:-}" ]; then
	[ "$mode" = integrated ] || { printf 'External board requires integrated mode\n' >&2; exit 2; }
	: "${KEYCORE_PICO_BOARD:?Set KEYCORE_PICO_BOARD for the external board}"
	board=$KEYCORE_PICO_BOARD
	case "$board" in *[!a-zA-Z0-9_-]*) printf 'Invalid board name\n' >&2; exit 2 ;; esac
	KEYCORE_BOARD_DIR=$(CDPATH= cd -- "$KEYCORE_BOARD_DIR" && pwd)
	[ -f "$KEYCORE_BOARD_DIR/keycore-board.cmake" ] || { printf 'External board CMake file not found\n' >&2; exit 2; }
	set -- "$@" "-DKEYCORE_BOARD_DIR=$KEYCORE_BOARD_DIR"
	name="external-$board-$mode"
fi
# USBから書込みモードに入れる開発用UF2は既定の生成物と分離する。
usb_bootsel=${KEYCORE_USB_BOOTSEL:-0}
case "$usb_bootsel" in
	0) ;;
	1) [ "$mode" != baseline ] && [ -z "${KEYCORE_BOARD_DIR:-}" ] && [ "${KEYCORE_RESERVE_KEYMAP_FLASH:-0}" = 0 ] && [ "${KEYCORE_MANAGER_NCM_PREVIEW:-0}" = 0 ] || {
		printf 'USB BOOTSEL requires a standalone KeyCore build without reserved settings Flash or Manager NCM\n' >&2; exit 2; }
		board=${KEYCORE_PICO_BOARD:-pico}
		case "$board:$mode" in
			pico:minimal|pico:integrated|pico2:minimal|waveshare_rp2350_zero:minimal) ;;
			*) printf 'USB BOOTSEL unsupported for %s:%s\n' "$board" "$mode" >&2; exit 2 ;;
		esac
		name="$board-$mode-usb-bootsel" ;;
	*) printf 'Invalid KEYCORE_USB_BOOTSEL\n' >&2; exit 2 ;;
esac
# SS44共通UF2は独立成果物にし、既存の固定役割版を維持する。
ss44_unified=${KEYCORE_SS44_UNIFIED:-0}
case "$ss44_unified" in
	0) ;;
	1) [ "$board" = waveshare_rp2040_zero ] && [ "${KEYCORE_BOARD_DIR:-}" = "$root/keyboards/ss44" ] || { printf 'Unified firmware requires migrated SS44 RP2040-Zero\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_SS44_UNIFIED=ON
		name="$name-unified" ;;
	*) printf 'Invalid KEYCORE_SS44_UNIFIED\n' >&2; exit 2 ;;
esac
# NKRO版は独立した成果物にし、既存6KRO版は変更しない。
ss44_nkro=${KEYCORE_SS44_NKRO_PREVIEW:-0}
case "$ss44_nkro" in
	0) ;;
	1) [ "$board" = waveshare_rp2040_zero ] && [ "${KEYCORE_BOARD_DIR:-}" = "$root/keyboards/ss44" ] && [ "${KEYCORE_ENTROPY_EXPERIMENTAL_ROSC:-0}" = 0 ] || { printf 'NKRO requires non-entropy migrated SS44 RP2040-Zero\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_SS44_NKRO_PREVIEW=ON '-DKEYCORE_MODULES=debounce;keyboard_hid;layer;tap_hold;mod_tap;layer_tap;matrix;split;dynamic_keymap;configuration;storage_journal;tap_dance;nkro'
		name="$name-nkro" ;;
	*) printf 'Invalid KEYCORE_SS44_NKRO_PREVIEW\n' >&2; exit 2 ;;
esac
# Combo/Macroの評価版は試験割当を含むため独立した成果物にする。
ss44_combo_macro=${KEYCORE_SS44_COMBO_MACRO_PREVIEW:-0}
case "$ss44_combo_macro" in
	0) ;;
	1) [ "$board" = waveshare_rp2040_zero ] && [ "${KEYCORE_BOARD_DIR:-}" = "$root/keyboards/ss44" ] && [ "${KEYCORE_ENTROPY_EXPERIMENTAL_ROSC:-0}" = 0 ] && [ "${KEYCORE_SS44_TAP_DANCE_PREVIEW:-0}" = 1 ] && [ "${KEYCORE_SS44_FIDO_LOCAL_PRESENCE:-0}" = 1 ] || { printf 'Combo/Macro requires guarded SS44 Tap Dance/local presence\n' >&2; exit 2; }
		modules='debounce;keyboard_hid;layer;tap_hold;mod_tap;layer_tap;matrix;split;dynamic_keymap;configuration;storage_journal;tap_dance;combo;macro'
		if [ "$ss44_nkro" = 1 ]; then modules="$modules;nkro"; fi
		set -- "$@" -DKEYCORE_SS44_COMBO_MACRO_PREVIEW=ON "-DKEYCORE_MODULES=$modules"
		name="$name-combo-macro" ;;
	*) printf 'Invalid KEYCORE_SS44_COMBO_MACRO_PREVIEW\n' >&2; exit 2 ;;
esac
# One Shot/Key Overrideも通常版や既存評価版とは別の成果物にする。
ss44_interpret=${KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW:-0}
case "$ss44_interpret" in
	0) ;;
	1) [ "$mode" = integrated ] && [ "$board" = waveshare_rp2040_zero ] && [ "${KEYCORE_BOARD_DIR:-}" = "$root/keyboards/ss44" ] && [ "${KEYCORE_ENTROPY_EXPERIMENTAL_ROSC:-0}" = 0 ] && [ "${KEYCORE_SS44_TAP_DANCE_PREVIEW:-0}" = 1 ] && [ "${KEYCORE_SS44_FIDO_LOCAL_PRESENCE:-0}" = 1 ] && [ "${KEYCORE_EXTERNAL_RAM_CONFIG:-0}" = 1 ] || { printf 'One Shot/Key Override requires guarded SS44 Tap Dance/local presence\n' >&2; exit 2; }
		modules='debounce;keyboard_hid;layer;tap_hold;mod_tap;layer_tap;matrix;split;dynamic_keymap;configuration;storage_journal;tap_dance;one_shot;key_override'
		if [ "$ss44_nkro" = 1 ]; then modules="$modules;nkro"; fi
		if [ "$ss44_combo_macro" = 1 ]; then modules="$modules;combo;macro"; fi
		set -- "$@" -DKEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW=ON "-DKEYCORE_MODULES=$modules"
		name="$name-one-shot-override" ;;
	*) printf 'Invalid KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW\n' >&2; exit 2 ;;
esac
# 可変長履歴はNCM・全入力拡張との明示評価版に限定する。
ss44_compact=${KEYCORE_SS44_COMPACT_HISTORY_PREVIEW:-0}
case "$ss44_compact" in
	0) ;;
	1) [ "$ss44_combo_macro" = 1 ] && [ "$ss44_interpret" = 1 ] && [ "${KEYCORE_SS44_MANAGER_NCM_PREVIEW:-0}" = 1 ] && [ "${KEYCORE_SS44_HISTORY48_PREVIEW:-0}" = 1 ] || { printf 'Compact history requires SS44 NCM/history48/all extensions\n' >&2; exit 2; }
		[ "${KEYCORE_RUNTIME_STACK_EVALUATION:-0}" = 1 ] || { printf 'Compact history requires extended runtime stacks (use scripts/build-ss44-m4.sh)\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_SS44_COMPACT_HISTORY_PREVIEW=ON
		name="$name-compact-history" ;;
	*) printf 'Invalid KEYCORE_SS44_COMPACT_HISTORY_PREVIEW\n' >&2; exit 2 ;;
esac
# 未評価のROSCはPico 1とSS44の明示評価版だけに接続する。
entropy_eval=${KEYCORE_ENTROPY_EXPERIMENTAL_ROSC:-0}
case "$entropy_eval" in
	0) ;;
	1) [ "$mode" = minimal ] || [ "$mode" = integrated ] || { printf 'Entropy evaluation requires minimal or integrated mode\n' >&2; exit 2; }
		[ "${KEYCORE_RESERVE_KEYMAP_FLASH:-0}" = 0 ] || { printf 'Entropy evaluation requires no reserved Flash\n' >&2; exit 2; }
		if [ -n "${KEYCORE_BOARD_DIR:-}" ]; then
			[ "$board" = waveshare_rp2040_zero ] && [ "$KEYCORE_BOARD_DIR" = "$root/keyboards/ss44" ] && [ "${KEYCORE_SPLIT_RAW_EVIDENCE:-0}" = 1 ] || { printf 'Entropy evaluation requires the SS44 split v2 board\n' >&2; exit 2; }
		else
			[ "$board" = pico ] || { printf 'Entropy evaluation requires Pico 1\n' >&2; exit 2; }
		fi
		set -- "$@" -DKEYCORE_ENTROPY_EXPERIMENTAL_ROSC=ON
		name="$name-entropy-evaluation"
		;;
	*) printf 'Invalid KEYCORE_ENTROPY_EXPERIMENTAL_ROSC\n' >&2; exit 2 ;;
esac
# 外部分割ボードの生入力証拠版は通常版と別出力にする。
split_raw=${KEYCORE_SPLIT_RAW_EVIDENCE:-0}
case "$split_raw" in
	0) ;;
	1) [ -n "${KEYCORE_BOARD_DIR:-}" ] && [ "$mode" = integrated ] || { printf 'Split raw evidence requires external integrated board\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_SPLIT_RAW_EVIDENCE=ON ;;
	*) printf 'Invalid KEYCORE_SPLIT_RAW_EVIDENCE\n' >&2; exit 2 ;;
esac
# SS44のRAM設定実験は予約版・v2の外部RP2040-Zeroに限定する。
ram_config=${KEYCORE_EXTERNAL_RAM_CONFIG:-0}
case "$ram_config" in
	0) ;;
	1) [ "$split_raw" = 1 ] && [ "$board" = waveshare_rp2040_zero ] && [ "${KEYCORE_RESERVE_KEYMAP_FLASH:-0}" = 1 ] || { printf 'RAM configuration requires reserved external RP2040-Zero split v2\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_EXTERNAL_RAM_CONFIG=ON ;;
	*) printf 'Invalid KEYCORE_EXTERNAL_RAM_CONFIG\n' >&2; exit 2 ;;
esac
# SS44の起動時復元はRAM設定実験に追加する。書込み経路は接続しない。
ss44_restore=${KEYCORE_EXTERNAL_FLASH_RESTORE:-0}
case "$ss44_restore" in
	0) ;;
	1) [ "$ram_config" = 1 ] && [ "$KEYCORE_BOARD_DIR" = "$root/keyboards/ss44" ] || { printf 'SS44 restore requires the migrated guarded RAM board\n' >&2; exit 2; } ;;
	*) printf 'Invalid KEYCORE_EXTERNAL_FLASH_RESTORE\n' >&2; exit 2 ;;
esac
# SS44の書込み版は起動復元・固定TinyUSB・予約領域の組合せだけで明示生成する。
ss44_style=${KEYCORE_SS44_CONFIG_APPROVAL_STYLE:-timed}
ss44_source=${KEYCORE_SS44_CONFIG_APPROVAL_SOURCE:-matrix}
ss44_save=${KEYCORE_SS44_APPROVAL_SAVE_PREVIEW:-0}
case "$ss44_source" in
	matrix) ;;
	gpio|bootsel) [ "$ss44_save" = 1 ] || { printf 'Dedicated approval source requires SS44 approved save\n' >&2; exit 2; } ;;
	*) printf 'Invalid KEYCORE_SS44_CONFIG_APPROVAL_SOURCE\n' >&2; exit 2 ;;
esac
case "$ss44_style" in
	timed) ;;
	held) [ "$ss44_save" = 1 ] && [ "$ss44_source" = gpio ] || { printf 'Held settings approval requires dedicated GP8\n' >&2; exit 2; } ;;
	operation) [ "$ss44_save" = 1 ] || { printf 'Operation approval requires SS44 approved save\n' >&2; exit 2; } ;;
	*) printf 'Invalid KEYCORE_SS44_CONFIG_APPROVAL_STYLE\n' >&2; exit 2 ;;
esac
case "$ss44_save" in
	0) ;;
	1) [ "$ss44_restore" = 1 ] || { printf 'SS44 approval save requires explicit restore configuration\n' >&2; exit 2; }
		ss44_notice=${KEYCORE_SS44_CONFIG_NOTICE:-rgb}
		case "$ss44_notice" in none|rgb|mono) ;; *) printf 'Invalid KEYCORE_SS44_CONFIG_NOTICE\n' >&2; exit 2 ;; esac
		set -- "$@" -DKEYCORE_SS44_APPROVAL_SAVE_PREVIEW=ON "-DKEYCORE_SS44_CONFIG_NOTICE=$ss44_notice" "-DKEYCORE_SS44_CONFIG_APPROVAL_SOURCE=$ss44_source" "-DKEYCORE_SS44_CONFIG_APPROVAL_STYLE=$ss44_style" ;;
	*) printf 'Invalid KEYCORE_SS44_APPROVAL_SAVE_PREVIEW\n' >&2; exit 2 ;;
esac
ss44_dance=${KEYCORE_SS44_TAP_DANCE_PREVIEW:-0}
case "$ss44_dance" in
	0) ;;
	1) [ "$ram_config" = 1 ] && [ "$KEYCORE_BOARD_DIR" = "$root/keyboards/ss44" ] || { printf 'SS44 Tap Dance requires migrated guarded RAM configuration\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_SS44_TAP_DANCE_PREVIEW=ON ;;
	*) printf 'Invalid KEYCORE_SS44_TAP_DANCE_PREVIEW\n' >&2; exit 2 ;;
esac
# 48KiB履歴版は承認保存・Tap Dance・起動復元を必須とする。
ss44_history=${KEYCORE_SS44_HISTORY48_PREVIEW:-0}
case "$ss44_history" in
	0) ;;
	1) [ "$ss44_save" = 1 ] && [ "$ss44_dance" = 1 ] || { printf 'SS44 history requires approved save and Tap Dance\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_SS44_HISTORY48_PREVIEW=ON ;;
	*) printf 'Invalid KEYCORE_SS44_HISTORY48_PREVIEW\n' >&2; exit 2 ;;
esac
# 左側物理キーによるFIDO承認は明示したSS44版だけで生成する。
ss44_presence=${KEYCORE_SS44_FIDO_LOCAL_PRESENCE:-0}
ss44_fido_mode=${KEYCORE_SS44_FIDO_PRESENCE_MODE:-hold}
ss44_fido_keys=${KEYCORE_SS44_FIDO_PRESENCE_KEYS:-1048576}
ss44_fido_hold=${KEYCORE_SS44_FIDO_PRESENCE_HOLD_MS:-1000}
ss44_fido_input=${KEYCORE_SS44_FIDO_INPUT_POLICY:-suppress}
ss44_fido_notice=${KEYCORE_SS44_FIDO_NOTICE_STYLE:-rgb}
ss44_fido_suffix=
if [ "$ss44_fido_mode:$ss44_fido_keys:$ss44_fido_hold:$ss44_fido_input:$ss44_fido_notice" != hold:1048576:1000:suppress:rgb ]; then
	[ "$ss44_presence" = 1 ] || { printf 'SS44 FIDO policy requires explicit local presence\n' >&2; exit 2; }
	case "$ss44_fido_mode" in any|key|hold|chord) ;; *) printf 'Invalid SS44 FIDO presence mode\n' >&2; exit 2 ;; esac
	case "$ss44_fido_input" in forward|suppress|conditional) ;; *) printf 'Invalid SS44 FIDO input policy\n' >&2; exit 2 ;; esac
	case "$ss44_fido_notice" in none|rgb|mono) ;; *) printf 'Invalid SS44 FIDO notice style\n' >&2; exit 2 ;; esac
	for value in "$ss44_fido_keys" "$ss44_fido_hold"; do
		case "$value" in ''|*[!0-9]*|0[0-9]*) printf 'Invalid SS44 FIDO numeric policy\n' >&2; exit 2 ;; esac
		[ "${#value}" -le 7 ] || { printf 'SS44 FIDO numeric policy out of range\n' >&2; exit 2; }
	done
	[ "$ss44_fido_keys" -le 4194303 ] && [ "$ss44_fido_hold" -le 10000 ] || { printf 'SS44 FIDO numeric policy out of range\n' >&2; exit 2; }
	ss44_fido_suffix="-policy-$ss44_fido_mode-$ss44_fido_keys-$ss44_fido_hold-$ss44_fido_input-$ss44_fido_notice"
fi
case "$ss44_presence" in
	0) ;;
	1) [ "$board" = waveshare_rp2040_zero ] && [ "${KEYCORE_BOARD_DIR:-}" = "$root/keyboards/ss44" ] && [ "$entropy_eval" = 0 ] && { [ "$ram_config" = 0 ] || [ "$ss44_save" = 1 ]; } || { printf 'SS44 local FIDO presence requires isolated or local-approval board\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_SS44_FIDO_LOCAL_PRESENCE=ON "-DKEYCORE_SS44_FIDO_PRESENCE_MODE=$ss44_fido_mode" "-DKEYCORE_SS44_FIDO_PRESENCE_KEYS=$ss44_fido_keys" "-DKEYCORE_SS44_FIDO_PRESENCE_HOLD_MS=$ss44_fido_hold" "-DKEYCORE_SS44_FIDO_INPUT_POLICY=$ss44_fido_input" "-DKEYCORE_SS44_FIDO_NOTICE_STYLE=$ss44_fido_notice" ;;
	*) printf 'Invalid KEYCORE_SS44_FIDO_LOCAL_PRESENCE\n' >&2; exit 2 ;;
esac
[ "$ss44_source" != bootsel ] || [ "$ss44_presence" = 1 ] || { printf 'BOOTSEL approval requires independent local FIDO presence\n' >&2; exit 2; }
# 読取り専用の試作ポートは予約版Pico 1のみ明示的に有効化する。
port=${KEYCORE_EXPERIMENTAL_RESERVED_PORT:-0}
case "$port" in
	0) ;;
	1) [ "$mode" = integrated ] && [ "${KEYCORE_RESERVE_KEYMAP_FLASH:-0}" = 1 ] && [ -z "${KEYCORE_BOARD_DIR:-}" ] || { printf 'Experimental port requires reserved Pico 1 integrated mode\n' >&2; exit 2; } ;;
	*) printf 'Invalid KEYCORE_EXPERIMENTAL_RESERVED_PORT\n' >&2; exit 2 ;;
esac
# USB完了通知の試作は予約版ポートだけに限定する。既定では書込みなし。
usb_completion=${KEYCORE_EXPERIMENTAL_USB_COMPLETION:-0}
case "$usb_completion" in
	0) ;;
	1) [ "$port" = 1 ] || { printf 'USB completion requires experimental reserved port\n' >&2; exit 2; } ;;
	*) printf 'Invalid KEYCORE_EXPERIMENTAL_USB_COMPLETION\n' >&2; exit 2 ;;
esac
# 実書込み経路は独立した明示指定がある場合だけ生成する。
write_save=${KEYCORE_EXPERIMENTAL_SAVE_WRITE:-0}
case "$write_save" in
	0) ;;
	1) [ "$usb_completion" = 1 ] || { printf 'Save write requires experimental USB completion\n' >&2; exit 2; } ;;
	*) printf 'Invalid KEYCORE_EXPERIMENTAL_SAVE_WRITE\n' >&2; exit 2 ;;
esac
# Picoの通常キー承認は独立した読取り専用評価構成とする。
pico_presence=${KEYCORE_PICO_FIDO_LOCAL_PRESENCE:-0}
case "$pico_presence" in
	0) ;;
	1) [ "$mode" = integrated ] && [ "$board" = pico ] && [ -z "${KEYCORE_BOARD_DIR:-}" ] && [ "$entropy_eval" = 0 ] && [ "$port" = 0 ] && [ "${KEYCORE_RESERVE_KEYMAP_FLASH:-0}" = 0 ] && [ "${KEYCORE_MANAGER_NCM_PREVIEW:-0}" = 0 ] || { printf 'Pico local FIDO presence requires isolated read-only integrated mode\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_PICO_FIDO_LOCAL_PRESENCE=ON
		name="$name-local-presence" ;;
	*) printf 'Invalid KEYCORE_PICO_FIDO_LOCAL_PRESENCE\n' >&2; exit 2 ;;
esac
# 読取り専用ManagerはPico 1の隔離乱数評価版だけで明示生成する。
manager_ncm=${KEYCORE_MANAGER_NCM_PREVIEW:-0}
case "$manager_ncm" in
	0) ;;
	1) [ "$mode" = integrated ] && [ "$board" = pico ] && [ -z "${KEYCORE_BOARD_DIR:-}" ] && [ "$entropy_eval" = 1 ] && [ "${KEYCORE_RESERVE_KEYMAP_FLASH:-0}" = 0 ] && [ "$port" = 0 ] && [ "$usb_completion" = 0 ] && [ "$write_save" = 0 ] || { printf 'Manager NCM requires isolated Pico 1 integrated entropy evaluation\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_MANAGER_NCM_PREVIEW=ON
		name="$name-manager-ncm-preview" ;;
	*) printf 'Invalid KEYCORE_MANAGER_NCM_PREVIEW\n' >&2; exit 2 ;;
esac
# 短絡不要の診断版はPico読取り専用評価版だけに限定し、別成果物にする。
manager_auto=${KEYCORE_MANAGER_NCM_AUTO_START:-0}
case "$manager_auto" in
	0) ;;
	1) [ "$manager_ncm" = 1 ] || { printf 'Manager auto-start requires isolated Pico NCM preview\n' >&2; exit 2; }
		name="$name-auto-start" ;;
	*) printf 'Invalid KEYCORE_MANAGER_NCM_AUTO_START\n' >&2; exit 2 ;;
esac
# 物理操作診断版は自動開始せず、別成果物にする。
manager_gpio=${KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC:-0}
case "$manager_gpio" in
	0) ;;
	1) [ "$manager_ncm" = 1 ] && [ "$manager_auto" = 0 ] || { printf 'GPIO diagnostic requires physical Pico NCM preview\n' >&2; exit 2; }
		name="$name-gpio-diagnostic" ;;
	*) printf 'Invalid KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC\n' >&2; exit 2 ;;
esac
# SS44のNCM評価版は既存の48KiB保存構成と個別承認を使用し、設定HIDを提供しない。
ss44_manager_ncm=${KEYCORE_SS44_MANAGER_NCM_PREVIEW:-0}
case "$ss44_manager_ncm" in
	0) ;;
	1) [ "$ss44_history" = 1 ] && [ "$ss44_presence" = 1 ] && [ "$ss44_source" = matrix ] && [ "$ss44_style" = operation ] && [ "$manager_ncm" = 0 ] && [ "$entropy_eval" = 0 ] && [ "$KEYCORE_BOARD_DIR" = "$root/keyboards/ss44" ] || { printf 'SS44 Manager NCM requires history48, local FIDO presence and matrix operation approval\n' >&2; exit 2; }
		set -- "$@" -DKEYCORE_SS44_MANAGER_NCM_PREVIEW=ON ;;
	*) printf 'Invalid KEYCORE_SS44_MANAGER_NCM_PREVIEW\n' >&2; exit 2 ;;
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
. "$root/scripts/verify-upstream.sh"
# 固定した上流コードにだけ変更を適用する。
verify_upstream_checkout "$PICO_FIDO_DIR" "$PICO_FIDO_REV"
verify_upstream_checkout "$PICO_FIDO_DIR/pico-keys-sdk" "$PICO_KEYS_REV"
verify_upstream_checkout "$PICO_SDK_PATH" "$PICO_SDK_REV"
verify_upstream_checkout "$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls" "$MBEDTLS_REV"
verify_upstream_checkout "$PICO_FIDO_DIR/pico-keys-sdk/third-party/tinycbor" "$TINYCBOR_REV"
verify_upstream_checkout "$PICO_SDK_PATH/lib/tinyusb" "$TINYUSB_REV"
# 大きなCTAPスタックフレームを隔離評価する。通常版の既定値は変更しない。
stack_eval=${KEYCORE_RUNTIME_STACK_EVALUATION:-0}
case "$stack_eval" in
	0) ;;
	1) [ "$mode" != baseline ] && { [ "$board" = pico ] || [ "$board" = waveshare_rp2040_zero ]; } || { printf 'Stack evaluation requires RP2040 minimal/integrated\n' >&2; exit 2; }
		name="$name-stack16-8" ;;
	*) printf 'Invalid KEYCORE_RUNTIME_STACK_EVALUATION\n' >&2; exit 2 ;;
esac
# 実行時計測は拡張スタックを確保した隔離評価版だけに接続する。
memory_eval=${KEYCORE_RUNTIME_MEMORY_EVALUATION:-0}
case "$memory_eval" in
	0) ;;
	1) [ "$stack_eval" = 1 ] || { printf 'Runtime memory evaluation requires extended stacks\n' >&2; exit 2; }
		name="$name-memory-evaluation" ;;
	*) printf 'Invalid KEYCORE_RUNTIME_MEMORY_EVALUATION\n' >&2; exit 2 ;;
esac
# 前回のCMakeキャッシュや生成物を再利用しない。
mkdir -p "$root/build"
run=$(mktemp -d "$root/build/$name.XXXXXX")
build="$run/output"
source="$PICO_FIDO_DIR"
if [ "$mode" != baseline ]; then
	source="$run/source"
	if [ "$manager_ncm" = 1 ] || [ "$ss44_manager_ncm" = 1 ]; then
		python3 "$root/scripts/prepare-firmware.py" "$PICO_FIDO_DIR" "$source" "$mode" --manager-ncm-preview
	elif [ "$usb_bootsel" = 1 ]; then
		python3 "$root/scripts/prepare-firmware.py" "$PICO_FIDO_DIR" "$source" "$mode" --usb-bootsel
	else
		python3 "$root/scripts/prepare-firmware.py" "$PICO_FIDO_DIR" "$source" "$mode"
	fi
fi
if [ "$entropy_eval" = 1 ]; then python3 "$root/scripts/stage-entropy.py" "$source"; fi
if [ "$ss44_unified" = 1 ]; then python3 "$root/scripts/stage-ss44-unified.py" "$source"; fi
if [ "$ss44_nkro" = 1 ]; then python3 "$root/scripts/stage-ss44-nkro.py" "$source"; fi
if [ "$mode" = integrated ]; then python3 "$root/scripts/stage-oath-keyboard-endpoint.py" "$source"; fi
if [ "$ss44_manager_ncm" = 1 ]; then
	python3 "$root/scripts/stage-manager-basic.py" "$source" --ss44
fi
if [ "$manager_ncm" = 1 ]; then
	if [ "$manager_auto" = 1 ]; then python3 "$root/scripts/stage-manager-basic.py" "$source" --auto-start;
	elif [ "$manager_gpio" = 1 ]; then python3 "$root/scripts/stage-manager-basic.py" "$source" --gpio-diagnostic;
	else python3 "$root/scripts/stage-manager-basic.py" "$source"; fi
	python3 "$root/scripts/stage-tinyusb-ncm.py" "$PICO_SDK_PATH/lib/tinyusb" "$run/tinyusb"
	set -- "$@" "-DPICO_TINYUSB_PATH=$run/tinyusb"
fi
linker="$PICO_SDK_PATH/src/rp2_common/pico_crt0/rp2040/memmap_default.ld"
# 対象の2MiB RP2040ボードでのみ予約領域を有効にする。
reserve=${KEYCORE_RESERVE_KEYMAP_FLASH:-0}
case "$reserve" in
	0) ;;
	1)
		[ "$mode" = integrated ] || { printf 'Reservation requires integrated mode\n' >&2; exit 2; }
		case "$board" in pico|waveshare_rp2040_zero) ;; *) printf 'Unsupported Flash layout\n' >&2; exit 2 ;; esac
		if [ "$ss44_history" = 1 ]; then history_flag=--history-48; else history_flag=; fi
		python3 "$root/scripts/reserve-keymap-flash.py" reserve "$PICO_SDK_PATH/src/rp2_common/pico_crt0/rp2040/memmap_default.ld" "$run/keycore-reserved.ld" $history_flag
		linker="$run/keycore-reserved.ld"
		;;
	*) printf 'Invalid KEYCORE_RESERVE_KEYMAP_FLASH\n' >&2; exit 2 ;;
esac
if [ "$reserve" = 1 ]; then set -- "$@" "-DKEYCORE_RESERVED_LINKER=$linker"; fi
if [ "$stack_eval" = 1 ]; then
	python3 "$root/scripts/reserve-runtime-stack.py" "$linker" "$run/keycore-stack.ld"
	set -- "$@" "-DKEYCORE_RUNTIME_LINKER=$run/keycore-stack.ld"
	flags='-DPICO_STACK_SIZE=8192 -DPICO_CORE1_STACK_SIZE=16384'
	export CFLAGS="${CFLAGS:-} $flags" CXXFLAGS="${CXXFLAGS:-} $flags" ASMFLAGS="${ASMFLAGS:-} $flags"
fi
if [ "$port" = 1 ]; then python3 "$root/scripts/attach-reserved-port.py" "$source"; fi
if [ "$ss44_restore" = 1 ]; then
	if [ "$ss44_manager_ncm" = 1 ]; then python3 "$root/scripts/attach-reserved-port.py" "$source" --ss44-restore --manager-ncm;
	else python3 "$root/scripts/attach-reserved-port.py" "$source" --ss44-restore; fi
fi
if [ "$usb_completion" = 1 ] || [ "$ram_config" = 1 ]; then
	if [ "$ss44_manager_ncm" = 1 ]; then python3 "$root/scripts/stage-tinyusb-save.py" "$PICO_SDK_PATH/lib/tinyusb" "$run/tinyusb" --with-ncm;
	else python3 "$root/scripts/stage-tinyusb-save.py" "$PICO_SDK_PATH/lib/tinyusb" "$run/tinyusb"; fi
	set -- "$@" "-DPICO_TINYUSB_PATH=$run/tinyusb"
fi
if [ "$usb_completion" = 1 ]; then set -- "$@" -DKEYCORE_EXPERIMENTAL_USB_COMPLETION=ON; fi
if [ "$ram_config" = 1 ] || [ "$ss44_presence" = 1 ]; then python3 "$root/scripts/stage-ss44-ram.py" "$source"; fi
if [ "$write_save" = 1 ]; then set -- "$@" -DKEYCORE_EXPERIMENTAL_SAVE_WRITE=ON; fi
# GCCの関数単位フレーム情報を明示評価時だけ生成する。実行時ピークとは別に扱う。
if [ "$memory_eval" = 1 ]; then
	python3 "$root/scripts/stage-runtime-oom.py" "$source"
	python3 "$root/scripts/stage-runtime-memory.py" "$source"
	set -- "$@" "-DKEYCORE_RUNTIME_HEAP_BUDGET_BYTES=${KEYCORE_RUNTIME_HEAP_BUDGET_BYTES-270336}"
elif [ "${KEYCORE_RUNTIME_HEAP_BUDGET_BYTES+x}" = x ]; then
	printf 'Heap budget requires runtime memory evaluation\n' >&2
	exit 2
fi
stack_report=${KEYCORE_STACK_USAGE_REPORT:-0}
case "$stack_report" in
	0) ;;
	1) export CFLAGS="${CFLAGS:-} -fstack-usage" CXXFLAGS="${CXXFLAGS:-} -fstack-usage" ;;
	*) printf 'Invalid KEYCORE_STACK_USAGE_REPORT\n' >&2; exit 2 ;;
esac
cmake -S "$source" -B "$build" -G Ninja -DPICO_BOARD="$board" -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF -DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF -DKEYCORE_ROOT="$root/keycore" "$@"
cmake --build "$build"
[ -s "$build/pico_fido.uf2" ] || { printf 'UF2 not found\n' >&2; exit 1; }
if [ "$reserve" = 1 ]; then
	python3 "$root/scripts/reserve-keymap-flash.py" verify "$build/pico_fido.uf2" $history_flag
	name="$name-reserved"
fi
if [ "$port" = 1 ]; then name="$name-port"; fi
if [ "$usb_completion" = 1 ]; then name="$name-usb"; fi
if [ "$write_save" = 1 ]; then name="$name-write"; fi
if [ "$split_raw" = 1 ]; then name="$name-split-v2"; fi
if [ "$ram_config" = 1 ]; then name="$name-ram"; fi
if [ "$ss44_restore" = 1 ]; then name="$name-restore"; fi
if [ "$ss44_save" = 1 ]; then name="$name-approval-save"; if [ "$ss44_notice" != rgb ]; then name="$name-notice-$ss44_notice"; fi; fi
if [ "$ss44_source" != matrix ]; then name="$name-approval-$ss44_source"; fi
if [ "$ss44_style" != timed ]; then name="$name-$ss44_style"; fi
if [ "$ss44_dance" = 1 ]; then name="$name-tap-dance"; fi
if [ "$ss44_history" = 1 ]; then name="$name-history48"; fi
if [ "$ss44_presence" = 1 ]; then name="$name-local-presence$ss44_fido_suffix"; fi
if [ "$ss44_manager_ncm" = 1 ]; then name="$name-manager-ncm"; fi
profile=auth
if [ "$reserve" = 1 ]; then profile=reserved; fi
if [ "$ss44_history" = 1 ]; then profile=history48; fi
case "$board" in
	pico2) profile=pico2-auth ;;
	waveshare_rp2350_zero) profile=rp2350-zero-auth ;;
esac
python3 "$root/scripts/firmware-size.py" "$build/pico_fido.uf2" --profile "$profile" --output "$run/size.json"
# 拡張スタック評価版は実ELFの予約境界も一致した場合だけ集約する。
if [ "$ss44_compact" = 1 ]; then
	python3 "$root/scripts/elf-size.py" "$build/pico_fido.elf" --output "$run/elf-size.json" --require-runtime-stacks --match-history48-uf2 "$build/pico_fido.uf2"
elif [ "$stack_eval" = 1 ]; then
	python3 "$root/scripts/elf-size.py" "$build/pico_fido.elf" --output "$run/elf-size.json" --require-runtime-stacks
elif [ "$profile" != rp2350-zero-auth ] && [ "$profile" != pico2-auth ]; then
	python3 "$root/scripts/elf-size.py" "$build/pico_fido.elf" --output "$run/elf-size.json"
fi
out="$root/build/$name"
mkdir -p "$out"
if [ -s "$run/elf-size.json" ]; then cp "$run/elf-size.json" "$out/elf-size.json"; fi
cp "$run/size.json" "$out/size.json"
# 非計測版でも独立スタック構成のNewlib内部排他を必須とする。
if [ "$stack_eval" = 1 ]; then
	arm-none-eabi-objdump -d --disassemble=_malloc_r "$build/pico_fido.elf" > "$run/runtime-memory-malloc.txt"
	for hook in __wrap___malloc_lock __wrap___malloc_unlock; do
		grep -q "<$hook>" "$run/runtime-memory-malloc.txt" || { printf 'Runtime memory malloc hook not linked: %s\n' "$hook" >&2; exit 1; }
	done
fi
if [ "$memory_eval" = 1 ]; then
	# 評価版のELFはデバッガーから数値を確認するために保存する。
	arm-none-eabi-objdump -d --disassemble=_sbrk_r "$build/pico_fido.elf" > "$out/runtime-memory-sbrk.txt"
	grep -q '<__wrap__sbrk>' "$out/runtime-memory-sbrk.txt" || { printf 'Runtime memory sbrk wrapper not linked\n' >&2; exit 1; }
	cat "$run/runtime-memory-malloc.txt" >> "$out/runtime-memory-sbrk.txt"
	for fn in cbor_make_credential cbor_get_assertion credential_load cmd_authenticate cbor_config cbor_client_pin _cbor_value_dup_string; do
		arm-none-eabi-objdump -d --disassemble="$fn" "$build/pico_fido.elf" > "$run/runtime-memory-call.txt"
		grep -q '<keycore_runtime_try_calloc>' "$run/runtime-memory-call.txt" || { printf 'Recoverable allocation not linked: %s\n' "$fn" >&2; exit 1; }
		cat "$run/runtime-memory-call.txt" >> "$out/runtime-memory-sbrk.txt"
	done
	cp "$build/pico_fido.elf" "$out/runtime-memory.elf"
else
	rm -f "$out/runtime-memory.elf" "$out/runtime-memory-sbrk.txt"
fi
# 非計測版も独立スタック境界を生成後に再検査できるようELFを保持する。
if [ "$stack_eval" = 1 ] && [ "$memory_eval" = 0 ]; then
	cp "$build/pico_fido.elf" "$out/firmware.elf"
else
	rm -f "$out/firmware.elf"
fi
if [ "$stack_report" = 1 ]; then
	python3 "$root/scripts/stack-usage.py" "$build" --output "$out/stack-usage.json"
else
	rm -f "$out/stack-usage.json"
fi
# コンパイル・インクルード・リンクの調査資料をローカルに保存する。
cp "$build/compile_commands.json" "$out/compile_commands.json"
cp "$build/pico_fido.elf.map" "$out/pico_fido.elf.map"
ninja -C "$build" -t deps > "$out/ninja-deps.txt"
ninja -C "$build" -t commands > "$out/ninja-commands.txt"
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
# 製品ELFの最適化後の消去処理を保存する。呼出し数だけで全経路の消去を保証しない。
if [ "$mode" != baseline ]; then
	arm-none-eabi-objdump -d --disassemble=cbor_client_pin "$build/pico_fido.elf" > "$out/pin-secret-disassembly.txt"
	arm-none-eabi-objdump -d --disassemble=mbedtls_platform_zeroize "$build/pico_fido.elf" >> "$out/pin-secret-disassembly.txt"
	: > "$out/credential-secret-disassembly.txt"
	for symbol in cbor_make_credential cbor_get_assertion verify_key derive_key scan_files_fido; do
		arm-none-eabi-objdump -d --disassemble="$symbol" "$build/pico_fido.elf" >> "$out/credential-secret-disassembly.txt"
	done
	printf 'PIN secret zeroization references (%s):\n' "$name"
	if ! grep -E '[[:space:]]bl[x]?[[:space:]].*<mbedtls_platform_zeroize[^>]*>' "$out/pin-secret-disassembly.txt"; then
		printf '%s\n' 'REVIEW REQUIRED: direct calls not found; inspect optimized/inlined implementation'
	fi
fi
cp "$build/pico_fido.uf2" "$out/pico_fido.uf2"
# 48KiBへの移行後は対応ビルドのUF2とmanifestを組み合わせて事前検査する。
if [ "$ss44_history" = 1 ]; then
	if [ "$ss44_compact" = 1 ]; then
		python3 "$root/scripts/reserve-keymap-flash.py" history48-manifest --compact-history "$out/pico_fido.uf2" "$out/history48-manifest.json"
	else
		python3 "$root/scripts/reserve-keymap-flash.py" history48-manifest "$out/pico_fido.uf2" "$out/history48-manifest.json"
	fi
fi
printf 'UF2: %s/pico_fido.uf2\n' "$out"
