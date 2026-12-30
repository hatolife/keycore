#!/bin/sh
# 0134。4入口を結合するM33の隔離検査。実サービスの代わりに固定マーカーを使う。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
if [ "$#" != 1 ]; then printf 'Usage: sh scripts/test-cmse-combined.sh <build>\n' >&2; exit 2; fi
run=$(CDPATH= cd -- "$1" && pwd)
sdk="$run/source/pico-keys-sdk"
(cd "$run/verified" && sha256sum -c SHA256SUMS)
umask 077
ulimit -c 0
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
cd "$work"
test="$root/tests/cmse"
platform="$root/keycore/platform/rp2350"
crypto="$work/crypto"
sh "$root/scripts/cmse-crypto.sh" "$run" "$crypto"
if arm-none-eabi-objdump -d "$crypto/libmbedtls.a" | grep -Eq "[[:space:]](vldr|vstr|vpush|vpop|vmov|vadd|vsub|vmul|vdiv)[[:space:].]"; then
	printf "Unexpected FP instruction in protected crypto\n" >&2; exit 1
fi
set -- -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -mfix-cmse-cve-2021-35465 -Os \
	-std=c++14 -Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables \
	-fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -nostdlib -fstack-usage -Wstack-usage=2048 \
	-Wl,--fatal-warnings,--gc-sections -DKEYCORE_CMSE_LAYOUT=1
secure(){
	arm-none-eabi-g++ -mcmse "-DMBEDTLS_CONFIG_FILE=\"$sdk/config/mbedtls_config.h\"" \
		-I"$sdk/third-party/mbedtls/include" "$@"
}
for role in assertion credential tls; do
	secure "$@" -DKEYCORE_CMSE_AN505_TEST=1 -c "$platform/cmse_$role.cpp" -o "$role.o"
	secure "$@" -DPICO_RP2350=1 -c "$platform/cmse_$role.cpp" -o "rp2350-$role.o"
done
secure "$@" -DKEYCORE_CMSE_AN505_TEST=1 -c "$test/combined.cpp" -o service.o
arm-none-eabi-g++ "$@" -c "$test/combined.cpp" -o ns.o
for trial in 1 2; do
	key=0x80020000
	tls=0x80020800
	if [ "$trial" -eq 2 ]; then key=0x80020400; tls=0x80020000; fi
	secure "$@" "-Wl,--defsym=__trial=$trial,--defsym=__gateway_start=0x100fffe0" \
		"-Wl,--defsym=__keycore_ns_mailbox=$key,--defsym=__keycore_tls_mailbox=$tls" \
		"-T$test/secure.ld" -Wl,--section-start=.gnu.sgstubs=0x100fffe0,--cmse-implib,--out-implib=api.o \
		service.o assertion.o credential.o tls.o "$crypto/libmbedtls.a" -lc -lgcc -o secure.elf
	# 最終リンク結果を検査する。libgccのNS呼出し補助にはFP状態の保存・復元命令が含まれる。
	arm-none-eabi-objdump -d secure.elf > secure.dis
	if ! awk '
		/^[[:xdigit:]]+ <[^>]+>:/ { function_name=$0 }
		/^[[:xdigit:]]+:[[:space:]]+[[:xdigit:] ]+[[:space:]]+v[a-z]/ {
			if (function_name !~ / <__gnu_cmse_nonsecure_call>:/) { print function_name; print; bad=1 }
			else if ($0 ~ /[[:space:]]vlstm[[:space:]]/) { save++ }
			else if ($0 ~ /[[:space:]]vlldm[[:space:]]/) { load++ }
			else if ($0 ~ /[[:space:]]vmovne[.]f32[[:space:]]/) { move++ }
			else { print function_name; print; bad=1 }
		}
		END { if (save!=1 || load!=1 || move!=1) { print "Unexpected NS call FP state sequence"; bad=1 }; exit bad }
	' secure.dis; then
		printf 'Unexpected FP instruction in protected image\n' >&2; exit 1
	fi
	arm-none-eabi-g++ "$@" "-Wl,--defsym=__trial=$trial,--defsym=__data_start=0x80021100" \
		"-T$test/ns.ld" ns.o api.o -lgcc -o ns.elf
	arm-none-eabi-nm --defined-only api.o > exports
	test "$(wc -l < exports)" -eq 4
	for name in keycore_assertion_begin keycore_assertion_poll keycore_credential_poll keycore_tls_step; do
		grep -Eq "^100fff(e[08]|f[08]) A $name$" exports
	done
	arm-none-eabi-objdump -d -j .gnu.sgstubs secure.elf > veneers
	test "$(grep -c '[[:space:]]sg$' veneers)" -eq 4
	arm-none-eabi-nm --defined-only secure.elf > symbols
	test "$(grep -c 'cmse_access5Entry4busyEvE4held$' symbols)" -eq 1
	test "$(grep -c 'cmse_access6Window7currentEvE8selected$' symbols)" -eq 1
	arm-none-eabi-size secure.elf ns.elf
	result=0
	timeout 15 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
		-semihosting-config enable=on,target=native -kernel secure.elf -device loader,file=ns.elf > trial.log 2>&1 || result=$?
	if [ "$result" -ne 0 ]; then printf 'Combined entry trial %s failed (%s)\n' "$trial" "$result" >&2; exit 1; fi
	if [ "$trial" = 1 ]; then calls=12; else calls=0; fi
	grep -qx "combined_calls=$calls" trial.log
	grep -E '^combined_(calls|stack|ns_stack)=[0-9]+$' trial.log
	printf 'M33 combined entry %s PASS\n' "$trial"
done
