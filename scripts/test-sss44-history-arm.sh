#!/bin/sh
# 模擬Flash専用。AN505のRAM以外には設定画像を保存しない。
set -eu
ulimit -c 0
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
cd "$work"
testdir="$root/tests/arm_history"
set -- -I"$root/keycore/include" -I"$root/keycore/auth" -I"$root/tests/fake"
for module in matrix debounce split keyboard_hid configuration dynamic_keymap layer tap_dance tap_hold storage_journal; do
	set -- "$@" -I"$root/keycore/modules/$module"
done
arm-none-eabi-g++ -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -Os -std=c++14 \
	-Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables \
	-ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=2048 -nostdlib -Wl,--fatal-warnings,--gc-sections \
	"$@" "-T$testdir/link.ld" "$testdir/main.cpp" "$testdir/../arm_vault_tls/startup.cpp" \
	-Wl,--start-group -lc -lgcc -Wl,--end-group -o history.elf
arm-none-eabi-size -A history.elf | grep -E '^\.(text|bss|data|stack|simulated)'
arm-none-eabi-nm --defined-only history.elf > symbols
if grep -Eq ' T (calloc|free|malloc|_sbrk|flash_range_erase|flash_range_program)$' symbols; then exit 1; fi
awk -F '\t' '$2>max {max=$2} END {if (!max) exit 1; print "Largest reported frame:",max,"bytes"}' ./*.su
timeout 60 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
	-semihosting-config enable=on,target=native -kernel history.elf
printf 'AN505 FG16 history evaluation PASS\n'
