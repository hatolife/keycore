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
# 明示選択のない構成、RAM編集版、実機用構成への混入を拒否する。
for option in -UKEYCORE_FG16_HISTORY_EVALUATION -DKEYCORE_FG16_RAM_EVALUATION=1 -DPICO_RP2350=1; do
	if arm-none-eabi-g++ -mcpu=cortex-m33 -mthumb -std=c++14 -x c++ -fsyntax-only "$@" \
		-DKEYCORE_FG16_HISTORY_EVALUATION=1 "$option" -include "$root/keycore/examples/sss44/settings_keyboard.hpp" \
		/dev/null > rejected.log 2>&1; then exit 1; fi
	grep -q 'Simulated FG16 history evaluation only' rejected.log
done
for test in main settings; do
	mkdir "$work/$test"
	cd "$work/$test"
	printf 'FG16 history %s\n' "$test"
	arm-none-eabi-g++ -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -Os -std=c++14 \
		-Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables \
		-ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=2048 -nostdlib -Wl,--fatal-warnings,--gc-sections \
		-DKEYCORE_FG16_EVALUATION=1 -DKEYCORE_FG16_HISTORY_EVALUATION=1 "$@" "-T$testdir/link.ld" "$testdir/$test.cpp" "$testdir/../arm_vault_tls/startup.cpp" \
		"$root/keycore/auth/physical_presence_bridge.cpp" \
		-Wl,--start-group -lc -lgcc -Wl,--end-group -o "$test.elf"
	arm-none-eabi-size -A "$test.elf" | grep -E '^\.(text|bss|data|stack|simulated)'
	arm-none-eabi-nm --defined-only "$test.elf" > symbols
	if grep -Eq ' [TtWw] (calloc|free|malloc|realloc|_sbrk|_Znwj|_Znaj|flash_range_erase|flash_range_program)$' symbols; then exit 1; fi
	awk -F '\t' '$2>max {max=$2} END {if (!max) exit 1; print "Largest reported frame:",max,"bytes" }' ./*.su
	timeout 60 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
		-semihosting-config enable=on,target=native -kernel "$test.elf"
done
printf 'AN505 FG16 history evaluation PASS\n'
