#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# M4受入候補は入力拡張・可変長履歴・独立スタックを同時に有効化する。
# 初期版の既定構成は変更せず、RP2040専用の詳細計測は0118で凍結。
if [ "$#" -ne 0 ]; then
	printf 'Usage: sh scripts/build-ss44-m4.sh\n' >&2
	exit 2
fi
exec env KEYCORE_SS44_NKRO_PREVIEW=1 KEYCORE_SS44_COMBO_MACRO_PREVIEW=1 \
	KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW=1 KEYCORE_SS44_COMPACT_HISTORY_PREVIEW=1 \
	KEYCORE_RUNTIME_STACK_EVALUATION=1 KEYCORE_STACK_USAGE_REPORT=1 \
	sh "$root/scripts/build-ss44-initial.sh"
