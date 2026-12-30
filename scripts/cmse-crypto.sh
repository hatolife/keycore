#!/bin/sh
# 0134。通常評価版と同じ固定Mbed TLSのソースと設定を、FPを禁止した隔離試験用に別途ビルドする。
set -eu
if [ "$#" != 2 ]; then printf 'Usage: sh scripts/cmse-crypto.sh <build> <new-directory>\n' >&2; exit 2; fi
run=$(CDPATH= cd -- "$1" && pwd)
sdk="$run/source/pico-keys-sdk"
mbed="$sdk/third-party/mbedtls"
umask 077
mkdir "$2"
cd "$2"
arm-none-eabi-ar t "$run/output/libmbedtls.a" > sources
test "$(wc -l < sources)" -eq 41
test "$(sort -u sources | wc -l)" -eq 41
if grep -Evq '^[a-z0-9_]+[.]c[.]o$' sources; then exit 1; fi
while IFS= read -r file; do
	arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -mcmse -mfix-cmse-cve-2021-35465 \
		-O3 -DNDEBUG -std=gnu11 -ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=4096 -Werror \
		"-DMBEDTLS_CONFIG_FILE=\"$sdk/config/mbedtls_config.h\"" -isystem "$mbed/include" \
		-c "$mbed/library/${file%.o}" -o "$file"
done < sources
arm-none-eabi-ar rcs libmbedtls.a ./*.c.o
