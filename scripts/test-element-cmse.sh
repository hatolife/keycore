#!/bin/sh
# check-fg16-arm.shが一時ディレクトリ内で呼ぶ。RP2350や実チップへ書き出さない。
set -eu
umask 077
ulimit -c 0
if [ "$#" -ne 2 ] || [ ! -f host/scp03_vector ] || [ ! -f scp03/libnxp_scp03.a ]; then
	printf 'Use scripts/check-fg16-arm.sh <build> --run-scp03\n' >&2; exit 2
fi
root=$1
evaluation=$2
sdk="$evaluation/source/pico-keys-sdk"
testdir="$root/tests/arm_scp03"
cmake --build host --target secure_vector assertion_vector
build=$PWD
set -- -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mfix-cmse-cve-2021-35465 -Os -std=c++14 \
	-Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables \
	-ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=2048 -nostdlib -Wl,--fatal-warnings,--gc-sections \
	-DKEYCORE_CMSE_LAYOUT=1 -DKEYCORE_CMSE_ELEMENT=1
compile_secure(){
	arm-none-eabi-g++ -mcmse -DKEYCORE_CMSE_AN505_TEST=1 "-DMBEDTLS_CONFIG_FILE=\"$sdk/config/mbedtls_config.h\"" \
		-I"$sdk/third-party/mbedtls/include" "$@"
}
run_suite() (
	mkdir "$suite"
	cd "$suite"
	if [ "$suite" = authority ]; then
		python3 "$root/tests/assertion_fixture.py" | "$build/host/assertion_vector"
		test "$(wc -c < public.bin)" = 177
		parser=parser.o; ordinary_src=authority; max=18
	else
		python3 "$root/tests/se050_enrollment.py" | "$build/host/secure_vector"
		test "$(wc -c < public.bin)" = 73
		parser=; ordinary_src=ns; max=4
	fi
	for file in protected public; do
		arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm \
			--rename-section .data=.rodata,alloc,load,readonly,data,contents "$file.bin" "$file.o"
	done
	if [ "$suite" = authority ]; then
		arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mcmse -Os -std=c11 \
			-fstack-usage -Wstack-usage=2048 -ffunction-sections -fdata-sections -DNDEBUG -ffreestanding \
			-c "$TINYCBOR_DIR/src/cborparser.c" -o parser.o
		compile_secure "$@" -DNDEBUG -isystem "$TINYCBOR_DIR/src" -c "$testdir/authority.cpp" -o service.o
	else
		compile_secure "$@" -c "$testdir/secure.cpp" -o service.o
	fi
	compile_secure "$@" -c "$root/keycore/platform/rp2350/cmse_assertion.cpp" -o gate.o
	compile_secure "$@" -c "$root/tests/arm_vault_tls/startup.cpp" -o startup.o
	arm-none-eabi-g++ "$@" -c "$root/tests/cmse/$ordinary_src.cpp" -o ns.o
	arm-none-eabi-objdump -d gate.o > gate.dis
	test "$(grep -c '[[:space:]]bxns[[:space:]]' gate.dis)" = 2
	for i in $(seq 0 15); do
		test "$(grep -c "vmov.f32[[:space:]]*s$i," gate.dis)" = 2
	done
	for trial in $(seq 1 "$max"); do
		compile_secure "$@" "-Wl,--defsym=__trial=$trial,--defsym=__keycore_ns_mailbox=0x80020000" \
			-Wl,--section-start=.gnu.sgstubs=0x100fffe0,--cmse-implib,--out-implib=secure-api.o \
			"-T$testdir/link.ld" -Wl,--wrap=calloc,--wrap=free service.o gate.o startup.o protected.o \
			${parser:+"$parser"} "$build/scp03/libnxp_scp03.a" "$build/nxp/libnxp_t1.a" "$evaluation/output/libmbedtls.a" \
			-Wl,--start-group -lc -lgcc -Wl,--end-group -o secure.elf
		arm-none-eabi-g++ "$@" "-Wl,--defsym=__trial=$trial,--defsym=__data_start=0x80020000" \
			"-T$root/tests/cmse/ns.ld" ns.o public.o secure-api.o -lgcc -o ns.elf
		arm-none-eabi-nm --defined-only secure-api.o > exported
		test "$(wc -l < exported)" = 2
		for fn in begin poll; do grep -Eq "^100fffe[08] A keycore_assertion_$fn$" exported; done
		arm-none-eabi-objdump -d -j .gnu.sgstubs secure.elf > veneers
		test "$(grep -c '[[:space:]]sg$' veneers)" = 2
		arm-none-eabi-nm --defined-only secure.elf > symbols
		arm-none-eabi-nm --defined-only ns.elf > ordinary
		for symbol in _binary_protected_bin_start __wrap_calloc __wrap_free mbedtls_ecdsa_read_signature \
				mbedtls_gcm_auth_decrypt nxScp03_AuthenticateChannel phNxpEseProto7816_Transceive; do
			grep -q " $symbol$" symbols
		done
		if [ "$suite" = authority ]; then
			for symbol in cbor_parser_init mbedtls_md_hmac; do grep -q " $symbol$" symbols; done
		fi
		grep -q ' _binary_public_bin_start$' ordinary
		if grep -Eq 'protected_bin|mbedtls|cbor_|nxScp|phNxp|keycore[0-9]|__wrap' ordinary ||
			grep -Eq ' T (calloc|free|malloc|_sbrk|mbedtls_ecdsa_sign|mbedtls_ecp_gen_key|mbedtls_pk_parse_key)$' symbols; then
			printf 'Unexpected code across CMSE boundary\n' >&2; exit 1
		fi
		arm-none-eabi-size secure.elf ns.elf
		if ! timeout 60 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
			-semihosting-config enable=on,target=native -kernel secure.elf -device loader,file=ns.elf > trial.log 2>&1; then
			grep -E '^failed_check=[0-9]+$' trial.log || true
			printf 'CMSE / SCP03 %s scenario %d failed\n' "$suite" "$trial" >&2; exit 1
		fi
		grep -qx "cmse_trial=$trial" trial.log
		case "$trial" in
			1|2|3|13|14|15|16) expected=892 ;;
			*) expected=0 ;;
		esac
		if [ "$suite" = authority ]; then
			revision=1
			if [ "$trial" = 6 ] || [ "$expected" = 892 ]; then revision=2; fi
			grep -qx "counter_revision=$revision" trial.log
		fi
		grep -qx "cmse_i2c=$expected" trial.log
		grep -E '^cmse_(trial|stack|heap|i2c)=[0-9]+$' trial.log
		printf 'CMSE / SCP03 %s scenario %d PASS\n' "$suite" "$trial"
	done
)
for suite in secure authority; do run_suite "$@"; done
