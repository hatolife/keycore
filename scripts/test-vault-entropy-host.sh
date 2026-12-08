#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${KEYCORE_ENTROPY_STAGE:?Set KEYCORE_ENTROPY_STAGE to the staged isolated Pico Fido source}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
# 固定上流へ適用済みの実関数を取り出し、暗号APIの障害と不正な出力長を注入する。
python3 - "$KEYCORE_ENTROPY_STAGE/src/fido/vault.c" "$work/vault_entropy_under_test.inc" <<'PY'
import sys
from pathlib import Path
text = Path(sys.argv[1]).read_text()
start = text.index('int vault_x448_generate(')
end = text.index('int vault_validate_certificate(', start)
Path(sys.argv[2]).write_text(text[start:end])
PY
for compiler in gcc clang; do
	"$compiler" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$work" "$root/tests/vault_entropy_fault.c" -o "$work/test"
	"$work/test"
done
