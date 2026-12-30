#!/bin/sh
# 0133。検証済みの評価版から固定SDKのスタック初期化だけをAN505用に抽出する。
set -eu
umask 077
ulimit -c 0
if [ "$#" != 1 ]; then printf 'Usage: sh scripts/test-rp2350-stack.sh <build>\n' >&2; exit 2; fi
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
run=$(CDPATH= cd -- "$1" && pwd)
(cd "$run/verified" && sha256sum -c SHA256SUMS)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
python3 "$root/tests/arm_stack/stage.py" "$run"
set -- -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mcmse -Os -ffreestanding \
	-ffunction-sections -fdata-sections -fno-unwind-tables -fno-asynchronous-unwind-tables
arm-none-eabi-gcc "$@" -c entry.S -o entry.o
arm-none-eabi-g++ "$@" -std=c++14 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -c "$root/tests/arm_stack/runtime.cpp" -o runtime.o
for trial in 0 1 2 3; do
	arm-none-eabi-g++ "$@" -nostdlib -Ttest.ld -Wl,--gc-sections,--fatal-warnings,--defsym=__trial="$((trial+1))" runtime.o entry.o -lc -lgcc -o test.elf
	if ! timeout 10 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
		-semihosting-config enable=on,target=native -kernel test.elf > trial.log 2>&1; then
		grep '^stack_' trial.log || true
		printf 'Stack limit trial %s failed\n' "$trial" >&2; exit 1
	fi
	grep -qx "stack_core=$((trial/2))" trial.log
	grep -qx "stack_fault=$((trial%2))" trial.log
	printf 'M33 SDK core%d, stack fault=%d PASS\n' "$((trial/2))" "$((trial%2))"
done
