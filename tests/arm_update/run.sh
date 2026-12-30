#!/bin/sh
# pico2_signing.pyが一時ディレクトリで作成した公開情報だけを使う。
set -eu
testdir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
evaluation=$1
case "$2" in
	minimal) board=0x50494332; role=1 ;;
	integrated) board=0x50494332; role=2 ;;
	sss44-left) board=0x46473136; role=3 ;;
	sss44-ram) board=0x46473136; role=4 ;;
	*) exit 2 ;;
esac
head -c 32 /dev/urandom > boot.bin
arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm \
	--rename-section .data=.rodata,alloc,load,readonly,data,contents boot.bin boot.o
sdk="$evaluation/source/pico-keys-sdk"
check(){
	arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm \
		--rename-section .data=.rodata,alloc,load,readonly,data,contents fixture.bin fixture.o
	arm-none-eabi-g++ -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mcmse -Os -std=c++14 \
		-Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables \
		-ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=2048 -nostdlib -Wl,--fatal-warnings,--gc-sections \
		-Wl,--wrap=calloc,--wrap=free "-DMBEDTLS_CONFIG_FILE=\"$sdk/config/mbedtls_config.h\"" \
		"-DKEYCORE_UPDATE_BOARD=$board" "-DKEYCORE_UPDATE_ROLE=$role" -I"$sdk/third-party/mbedtls/include" \
		"-T$testdir/link.ld" "$testdir/main.cpp" "$@" "$testdir/../arm_vault_tls/startup.cpp" fixture.o boot.o \
		"$evaluation/output/libmbedtls.a" -Wl,--start-group -lc -lgcc -Wl,--end-group -o test.elf
	arm-none-eabi-size -A test.elf | grep -E '^\.(text|bss|data|stack|simulated)'
	arm-none-eabi-nm --defined-only test.elf > test.symbols
	for symbol in __wrap_calloc __wrap_free mbedtls_ecdsa_verify mbedtls_ecp_check_pubkey mbedtls_sha256 mbedtls_md_hmac; do
		grep -q " T $symbol$" test.symbols || { printf 'Missing %s\n' "$symbol" >&2; exit 1; }
	done
	if grep -Eq ' T (calloc|free|malloc|_sbrk|mbedtls_ecdsa_sign|mbedtls_ecp_gen_key|mbedtls_pk_parse_key)$' test.symbols; then
		printf 'Unexpected allocation or private-key function\n' >&2; exit 1
	fi
	timeout 120 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
		-semihosting-config enable=on,target=native -kernel test.elf
}
cat issuer.point old-key.sha next-key.sha statement.sha next.sha approved.kcrm other-role.kcrm next.bin > fixture.bin
check "$testdir/boot.cpp"
printf 'AN505 release manifest, staged image, recheck and boot journal PASS\n'
cp rollback.mock fixture.bin
check -DKEYCORE_TEST_ROLLBACK=1
printf 'AN505 dual signatures, rollback, trial, confirmation and fallback PASS\n'
