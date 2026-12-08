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
KEYCORE_ENTROPY_STAGE="$work/minimal" sh "$root/scripts/test-vault-entropy-host.sh"
KEYCORE_ENTROPY_STAGE="$work/minimal" sh "$root/scripts/test-mse-entropy-host.sh"
# 自己署名証明書の生成で失敗を握り潰さず、所有鍵と途中出力を解放・消去する。
python3 - "$work/minimal/src/fido/fido.c" "$work/cert_entropy_under_test.inc" <<'PYCODE'
import sys
from pathlib import Path
text = Path(sys.argv[1]).read_text()
start = text.index('static int x509_create_cert(')
end = text.index('\n}\n', start) + 2
Path(sys.argv[2]).write_text(text[start:end] + '\n')
PYCODE
for compiler in gcc clang; do
	"$compiler" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -I"$work" "$root/tests/cert_entropy_fault.c" -o "$work/cert-entropy-$compiler"
	"$work/cert-entropy-$compiler"
done
# 上流設定ファイルを変更していないことを確認する。
cmp "$work/original.h" "$PICO_FIDO_DIR/$config"
printf 'NOT RUN: ARM link, CTAP end-to-end, hardware entropy evaluation\n'
# 実ステージのPIN鍵保存関数を、暗号・Flash障害を注入する局所試験に接続する。
python3 "$root/scripts/prepare-host-emulator.py" "$work/minimal" "$work/emulator" --minimal
cmake -S "$work/emulator" -B "$work/build" -G Ninja -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DENABLE_EMULATION=ON -DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF -DKEYCORE_ROOT="$root/keycore" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
fido_object=CMakeFiles/pico_fido.dir/src/fido/fido.c.o
platform_object=CMakeFiles/mbedtls.dir/pico-keys-sdk/third-party/mbedtls/library/platform_util.c.o
cmake --build "$work/build" --target "$fido_object" "$platform_object" CMakeFiles/pico_fido.dir/src/fido/cbor_client_pin.c.o CMakeFiles/pico_fido.dir/src/fido/cbor_reset.c.o CMakeFiles/pico_fido.dir/src/fido/management.c.o CMakeFiles/pico_fido.dir/src/fido/cbor_config.c.o CMakeFiles/pico_fido.dir/src/fido/cbor_vendor.c.o CMakeFiles/pico_fido.dir/src/fido/vault.c.o CMakeFiles/pico_fido.dir/pico-keys-sdk/src/rescue.c.o CMakeFiles/pico_fido.dir/pico-keys-sdk/src/crypto_utils.c.o
python3 - "$work/build" "$root/tests/pin_wrap_fault.c" "$work/test.o" <<'PY'
import json
import shlex
import subprocess
import sys
from pathlib import Path
build, source, output = sys.argv[1:]
commands = json.loads((Path(build) / 'compile_commands.json').read_text())
entry = next(c for c in commands if c['file'].endswith('/src/fido/fido.c'))
args = shlex.split(entry['command'])
args[args.index('-o') + 1] = output
assert args[-1] == entry['file']
args[-1] = source
subprocess.run(args, cwd=entry['directory'], check=True)
PY
# 局所試験では上流のアプリ登録constructorだけを除き、対象外関数をリンク時に破棄する。
objcopy --remove-section=.init_array --remove-section=.rela.init_array "$work/build/$fido_object" "$work/fido-test.o"
gcc -Wl,--gc-sections "$work/test.o" "$work/fido-test.o" "$work/build/$platform_object" -o "$work/pin-wrap-test"
"$work/pin-wrap-test"
# 消去前の全準備失敗と消去後の保存失敗を実Reset実装の模擬境界で検証する。
for compiler in gcc clang; do
	"$compiler" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -no-pie "$root/tests/reset_entropy_fault.c" -o "$work/reset-entropy-$compiler"
	"$work/reset-entropy-$compiler"
done
# PINと鍵の永続化途中・復旧途中の障害境界を試験する。
for compiler in gcc clang; do
	"$compiler" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -no-pie "$root/tests/pin_pair_fault.c" -o "$work/pin-pair-$compiler"
	"$work/pin-pair-$compiler"
done
# PIN照合後の旧形式移行と乱数・暗号・永続化障害の伝播を検証する。
for compiler in gcc clang; do
	"$compiler" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -no-pie "$root/tests/pin_migration_fault.c" -o "$work/pin-migration-$compiler"
	"$work/pin-migration-$compiler"
done
# 乱数故障の前に誤PINの制限状態が確定していることを確認する。
for compiler in gcc clang; do
	"$compiler" -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g -no-pie "$root/tests/pin_reject_fault.c" -o "$work/pin-reject-$compiler"
	"$work/pin-reject-$compiler"
done
