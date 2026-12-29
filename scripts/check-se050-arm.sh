#!/bin/sh
# Pico 2評価版で生成したMbed TLSへのリンクだけを検査する。実行・書込み用画像は作らない。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
if [ "$#" != 1 ]; then printf 'Usage: sh scripts/check-se050-arm.sh build/pico2-<mode>.<id>\n' >&2; exit 2; fi
run=$(CDPATH= cd -- "$1" && pwd)
sdk="$run/source/pico-keys-sdk"
test -r "$run/verified/SHA256SUMS" && test -r "$run/output/libmbedtls.a" || {
	printf 'Verified Pico 2 build and corresponding Mbed TLS required\n' >&2; exit 1;
}
(cd "$run/verified" && sha256sum -c SHA256SUMS)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
set -- -mcpu=cortex-m33 -mthumb -march=armv8-m.main+fp+dsp -mfloat-abi=softfp -mcmse
arm-none-eabi-g++ "$@" -std=c++14 -Os -Wall -Wextra -Werror -fno-exceptions -fno-rtti -ffreestanding \
	-fstack-usage -Wstack-usage=2048 -ffunction-sections -fdata-sections -DPICO_RP2350=1 \
	"-DMBEDTLS_CONFIG_FILE=\"$sdk/config/mbedtls_config.h\"" -I"$sdk/third-party/mbedtls/include" \
	-c "$root/tests/se050_arm.cpp" -o "$work/probe.o"
arm-none-eabi-g++ "$@" -nostartfiles --specs=nosys.specs -Wl,--gc-sections,--fatal-warnings,-e,0 \
	-Wl,-u,keycore_probe_element,-u,keycore_probe_create,-u,keycore_probe_assertion,-u,keycore_probe_delete,-u,keycore_probe_poll \
	"$work/probe.o" "$run/output/libmbedtls.a" -o "$work/link-test.elf"
arm-none-eabi-nm --defined-only "$work/link-test.elf" > "$work/symbols"
for fn in keycore_probe_element keycore_probe_create keycore_probe_assertion keycore_probe_delete keycore_probe_poll \
	mbedtls_ecp_check_pubkey mbedtls_ecdsa_read_signature mbedtls_sha256; do
	grep -q " T $fn$" "$work/symbols" || { printf 'Missing function %s\n' "$fn" >&2; exit 1; }
done
if grep -Eq ' T mbedtls_(ecdsa_(genkey|sign|write_signature)|ecp_(read_key|gen_key|write_key))' "$work/symbols"; then
	printf 'Unexpected private key operation\n' >&2; exit 1
fi
arm-none-eabi-size "$work/probe.o" "$work/link-test.elf"
awk -F '\t' '$2>max {max=$2} END {if (!max) exit 1; print "Largest reported driver frame:",max,"bytes"}' "$work/probe.su"
