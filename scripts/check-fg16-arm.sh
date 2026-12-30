#!/bin/sh
# 製品や0124にデバイス操作を含めない。呼出し元のないRAMリンク検査だけを行う。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
run_scp03=false
if [ "$#" = 2 ] && [ "$2" = --run-scp03 ]; then
	run_scp03=true
	KEYCORE_NXP_SCP03=1
	set -- "$1"
fi
if [ "$#" != 1 ] || [ -n "${PICO_BOARD_HEADER_DIRS:-}" ] || [ -n "${PICO_BOARD_CMAKE_DIRS:-}" ]; then
	printf 'Usage: sh scripts/check-fg16-arm.sh build/pico2-<mode>.<id> [--run-scp03]\n' >&2; exit 2
fi
evaluation=$(CDPATH= cd -- "$1" && pwd)
(cd "$evaluation/verified" && sha256sum -c SHA256SUMS)
. "$root/scripts/rp2350-build-env.sh"
umask 077
ulimit -c 0
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
set --
symbols='keycore_se050_bus_probe keycore_isolation_probe mbedtls_platform_zeroize'
if [ "${KEYCORE_NXP_SCP03:-0}" = 1 ]; then
	: "${NXP_PLUG_TRUST_DIR:?NXP source required for SCP03}"
	python3 scripts/stage_nxp_scp03.py "$NXP_PLUG_TRUST_DIR" "$work/nxp-stage"
	set -- -DKEYCORE_NXP_SCP03=ON
	symbols="$symbols keycore_se050_scp03_probe nxScp03_AuthenticateChannel se05x_Transform_scp se05x_DeCrypt"
	symbols="$symbols mbedtls_cipher_cmac mbedtls_aes_crypt_cbc mbedtls_ct_memcmp"
elif [ -n "${NXP_PLUG_TRUST_DIR:-}" ]; then
	python3 scripts/stage_nxp_t1.py "$NXP_PLUG_TRUST_DIR" "$work/nxp-stage"
fi
if [ -n "${NXP_PLUG_TRUST_DIR:-}" ]; then
	set -- "$@" "-DNXP_SOURCE=$work/nxp-stage"
	symbols="$symbols keycore_se050_t1_probe axI2CRead axI2CWrite phNxpEseProto7816_Transceive"
fi
cmake "$@" -S tests/fg16 -B "$work" -G Ninja -DCMAKE_BUILD_TYPE=Release -DEVALUATION="$evaluation" \
	-DPICO_BOARD=rp2350ss_fg16 -DPICO_PLATFORM=rp2350-arm-s -DPICO_TINYUSB_PATH="$PICO_SDK_PATH/lib/tinyusb"
cmake --build "$work"
arm-none-eabi-nm "$work/probe.elf" > "$work/symbols"
# SDKの初期化コードと区別し、検査側のオブジェクトで両バンクを読み戻していることを確認する。
arm-none-eabi-objdump -d "$work/CMakeFiles/probe.dir/link.cpp.o" > "$work/probe.dis"
for name in control control_ns msp msp_ns msplim msplim_ns; do
	grep -Eiq "[[:space:]]mrs[[:space:]]+[^,]+,[[:space:]]*$name$" "$work/probe.dis" || {
		printf 'Missing read of %s\n' "$name" >&2; exit 1
	}
done
for symbol in $symbols; do
	grep -q " T $symbol$" "$work/symbols" || { printf 'Missing %s\n' "$symbol" >&2; exit 1; }
done
if grep -Eq ' T (tud_|otp_|nxLog|axI2CWriteRead|i2c_.*blocking|flash_range_|multicore_launch_)' "$work/symbols"; then
	printf 'Unexpected dependency in probe\n' >&2; exit 1
fi
if [ -n "${NXP_PLUG_TRUST_DIR:-}" ]; then
	arm-none-eabi-nm -u "$work/nxp/libnxp_t1.a" > "$work/references"
	if grep -Eq ' U (malloc|calloc|free|realloc|printf|puts|nxLog|vprintf|fprintf|__assert_func|__gxx_personality|__cxa_throw)' "$work/references"; then
		printf 'Unexpected diagnostic or allocator dependency in NXP transport\n' >&2; exit 1
	fi
fi
if [ "${KEYCORE_NXP_SCP03:-0}" = 1 ]; then
	arm-none-eabi-nm -A -u "$work/scp03/libnxp_scp03.a" > "$work/scp-references"
	if grep -Eq ' U (printf|puts|nxLog|vprintf|fprintf|fwrite|malloc|calloc|realloc|free|__assert_func|__gxx_personality|__cxa_throw)' "$work/scp-references" ||
		grep -Eq '[.]c[.]o: +U memcmp$' "$work/scp-references" ||
		[ "$(grep -Ec '[.]c[.]o: +U mbedtls_ct_memcmp$' "$work/scp-references")" -ne 2 ]; then
		printf 'Unexpected dependency in SCP03 session\n' >&2; exit 1
	fi
fi
arm-none-eabi-size "$work/CMakeFiles/probe.dir/link.cpp.o" "$work/probe.elf"
python3 scripts/stack-usage.py "$work" --output "$work/frames.json"
if "$run_scp03"; then
	export TINYCBOR_DIR="$PICO_FIDO_DIR/pico-keys-sdk/third-party/tinycbor"
	# 実鍵を持たないホスト試験から、使い捨ての照合用バイト列を生成する。
	: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to the matching host libmbedcrypto.a}"
	export MBEDTLS_DIR="$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls"
	cmake -S tests/nxp_scp03 -B "$work/host" -G Ninja -DNXP_SOURCE="$work/nxp-stage" \
		-DKEYCORE_TEST_SCP03_VECTOR=ON -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Debug
	cmake --build "$work/host" --target scp03_vector
	cd "$work"
	python3 "$root/tests/se050_enrollment.py" | host/scp03_vector
	arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm \
		--rename-section .data=.rodata,alloc,load,readonly,data,contents fixture.bin fixture.o
	sdk="$evaluation/source/pico-keys-sdk"
	testdir="$root/tests/arm_scp03"
	arm-none-eabi-g++ -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mcmse -Os -std=c++14 \
		-Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables \
		-ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=2048 -nostdlib -Wl,--fatal-warnings,--gc-sections \
		-Wl,--wrap=calloc,--wrap=free "-DMBEDTLS_CONFIG_FILE=\"$sdk/config/mbedtls_config.h\"" \
		-I"$sdk/third-party/mbedtls/include" "-T$testdir/link.ld" "$testdir/main.cpp" "$root/tests/arm_vault_tls/startup.cpp" \
		fixture.o scp03/libnxp_scp03.a nxp/libnxp_t1.a "$evaluation/output/libmbedtls.a" \
		-Wl,--start-group -lc -lgcc -Wl,--end-group -o test.elf
	arm-none-eabi-size -A test.elf | grep -E '^\.(text|bss|data|stack)'
	arm-none-eabi-nm --defined-only test.elf > test.symbols
	for symbol in __wrap_calloc __wrap_free mbedtls_ecdsa_read_signature mbedtls_ecp_check_pubkey mbedtls_ct_memcmp mbedtls_hkdf_expand mbedtls_gcm_auth_decrypt nxScp03_AuthenticateChannel phNxpEseProto7816_Transceive; do
		grep -q " T $symbol$" test.symbols || { printf 'Missing %s\n' "$symbol" >&2; exit 1; }
	done
	if grep -Eq ' T (calloc|free|malloc|_sbrk|mbedtls_ecdsa_sign|mbedtls_ecp_gen_key|mbedtls_pk_parse_key)$' test.symbols; then
		printf 'Unexpected allocation or private-key function\n' >&2; exit 1
	fi
	timeout 120 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
		-semihosting-config enable=on,target=native -kernel test.elf
	printf 'AN505 NXP T=1 / AESKey / FIDO operation and key change PASS\n'
	sh "$root/scripts/test-element-cmse.sh" "$root" "$evaluation"
fi
