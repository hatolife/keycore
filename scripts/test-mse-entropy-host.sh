#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${KEYCORE_ENTROPY_STAGE:?Set KEYCORE_ENTROPY_STAGE to the staged isolated Pico Fido source}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
# 実ステージの状態消去と鍵交換関数を暗号・CBOR障害の模擬境界に接続する。
python3 - "$KEYCORE_ENTROPY_STAGE/src/fido/cbor_vendor.c" "$work/mse_entropy_under_test.inc" <<'PY'
import sys
from pathlib import Path
text = Path(sys.argv[1]).read_text()
clear = text[text.index('static void mse_clear('):text.index('int mse_decrypt_ct(')]
agree = text[text.index('static CborError mse_agree('):text.index('static int cbor_vendor_generic(')]
Path(sys.argv[2]).write_text(clear + agree)
PY
for compiler in gcc clang; do
	"$compiler" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$work" "$root/tests/mse_entropy_fault.c" -o "$work/test"
	"$work/test"
done
