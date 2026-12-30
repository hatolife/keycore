#!/bin/sh
# 0093。汎用Cortex-M33の実行試験。RP2350の実アドレスや実機設定を代用しない。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
if [ "$#" != 1 ]; then printf 'Usage: sh scripts/test-cmse.sh build/pico2-<mode>.<id>\n' >&2; exit 2; fi
run=$(CDPATH= cd -- "$1" && pwd)
sdk="$run/source/pico-keys-sdk"
(cd "$run/verified" && sha256sum -c SHA256SUMS)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
cd "$work"
test="$root/tests/cmse"
gate="$root/keycore/platform/rp2350/cmse_assertion.cpp"
set -- -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mfix-cmse-cve-2021-35465 -Os -std=c++14 -Wall -Wextra -Werror \
	-fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables -nostdlib \
	-fstack-usage -Wstack-usage=4096 -Wl,--fatal-warnings,--gc-sections
compile_secure(){
	arm-none-eabi-g++ -mcmse "-DMBEDTLS_CONFIG_FILE=\"$sdk/config/mbedtls_config.h\"" \
		-I"$sdk/third-party/mbedtls/include" "$@"
}
compile_secure "$@" -DPICO_RP2350=1 -c "$gate" -o rp2350.o
compile_secure "$@" -DPICO_RP2350=1 -c "$root/keycore/platform/rp2350/cmse_credential.cpp" -o credential.o
compile_secure "$@" -DKEYCORE_CMSE_AN505_TEST=1 -c "$gate" -o gate.o
arm-none-eabi-objdump -d rp2350.o credential.o > rp2350.dis
test "$(grep -c '[[:space:]]bxns[[:space:]]' rp2350.dis)" -eq 3
for i in $(seq 0 15); do
	test "$(grep -c "vmov.f32[[:space:]]*s$i," rp2350.dis)" -eq 3
done
for mode in normal deny split readonly layout; do
	mailbox=0x80010000
	data=0x80010000
	gate_start=0x10010000
	flags=
	if [ "$mode" = layout ]; then
		mailbox=0x80020000; data=0x80020000; gate_start=0x100fffe0; flags=-DKEYCORE_CMSE_LAYOUT=1
	fi
	if [ "$mode" = deny ]; then mailbox=0x30000000; flags=-DKEYCORE_CMSE_DENY=1; fi
	if [ "$mode" = split ]; then flags="-DKEYCORE_CMSE_DENY=1 -DKEYCORE_CMSE_SPLIT=1"; fi
	if [ "$mode" = readonly ]; then flags="-DKEYCORE_CMSE_DENY=1 -DKEYCORE_CMSE_READONLY=1"; fi
	compile_secure "$@" $flags "-Wl,--defsym=__gateway_start=$gate_start" "-T$test/secure.ld" -Wl,--section-start=.gnu.sgstubs=$gate_start,--cmse-implib,--out-implib=secure-api.o \
		"-Wl,--defsym=__keycore_ns_mailbox=$mailbox" "$test/secure.cpp" gate.o "$run/output/libmbedtls.a" \
		-Wl,--start-group -lc -lgcc -Wl,--end-group -o secure.elf
	arm-none-eabi-g++ "$@" $flags "-Wl,--defsym=__data_start=$data" "-T$test/ns.ld" "$test/ns.cpp" secure-api.o -lgcc -o ns.elf
	arm-none-eabi-objdump -d -j .gnu.sgstubs secure.elf > veneers
	arm-none-eabi-nm --defined-only secure-api.o > symbols
	test "$(wc -l < symbols)" -eq 2
	test "$(grep -c '[[:space:]]sg$' veneers)" -eq 2
	prefix=$(printf '%07x' "$((gate_start / 16))")
	for fn in begin poll; do grep -Eq "^${prefix}[08] A keycore_assertion_$fn$" symbols; done
	arm-none-eabi-size secure.elf ns.elf
	timeout 10 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
		-semihosting-config enable=on,target=native -kernel secure.elf -device loader,file=ns.elf
	printf 'Cortex-M33 CMSE %s PASS\n' "$mode"
done
arm-none-eabi-size rp2350.o credential.o gate.o
