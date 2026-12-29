#!/bin/sh
# Cortex-M33上でMbed TLSとRAM上の模擬Flashを実行する。実機用の画像は生成しない。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
if [ "$#" != 1 ]; then printf 'Usage: sh scripts/test-vault-arm.sh build/pico2-<mode>.<id>\n' >&2; exit 2; fi
run=$(CDPATH= cd -- "$1" && pwd)
sdk="$run/source/pico-keys-sdk"
(cd "$run/verified" && sha256sum -c SHA256SUMS)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
cd "$work"
test="$root/tests/arm_vault"
arm-none-eabi-g++ -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mcmse -Os -std=c++14 \
	-Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables \
	-ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=2048 -nostdlib -Wl,--fatal-warnings,--gc-sections \
	-Wl,--wrap=calloc,--wrap=free "-DMBEDTLS_CONFIG_FILE=\"$sdk/config/mbedtls_config.h\"" \
	-I"$sdk/third-party/mbedtls/include" -I"$root/keycore/include" "-T$test/vault.ld" "$test/main.cpp" \
	"$run/output/libmbedtls.a" -Wl,--start-group -lc -lgcc -Wl,--end-group -o vault.elf
arm-none-eabi-size -A vault.elf | grep -E '^\.(text|bss|data|stack|simulated)'
arm-none-eabi-nm --defined-only vault.elf > symbols
for fn in __wrap_calloc __wrap_free mbedtls_hkdf_extract mbedtls_gcm_auth_decrypt mbedtls_pkcs5_pbkdf2_hmac_ext; do
	grep -q " T $fn$" symbols || exit 1
done
if grep -Eq ' T (calloc|free|malloc|_sbrk)$' symbols; then exit 1; fi
awk -F '\t' '$2>max {max=$2} END {if (!max) exit 1; print "Largest reported frame:",max,"bytes"}' ./*.su
timeout 240 qemu-system-arm -M mps2-an505 -cpu cortex-m33 -display none -serial none -monitor none -nic none \
	-semihosting-config enable=on,target=native -kernel vault.elf
printf 'AN505 protected vault evaluation PASS\n'
