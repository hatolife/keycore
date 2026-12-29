#!/bin/sh
# Pico 2評価版で生成したMbed TLSへのリンクだけを検査する。実行・書込み用画像は作らない。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
if [ "$#" != 2 ]; then printf 'Usage: sh scripts/check-pico2-verifier.sh build/pico2-<mode>.<id> se050|update\n' >&2; exit 2; fi
case "$2" in
	se050)
		source=se050_arm
		symbols='keycore_probe_element keycore_probe_create keycore_probe_assertion keycore_probe_delete keycore_probe_poll'
		check=mbedtls_ecdsa_read_signature ;;
	update)
		source=pico2_update
		symbols=keycore_check_update
		check=mbedtls_ecdsa_verify ;;
	*) exit 2 ;;
esac
link=
for symbol in $symbols; do link="$link,-u,$symbol"; done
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
	-fstack-usage -Wstack-usage=2048 -ffunction-sections -fdata-sections -DPICO_RP2350=1 -DKEYCORE_ARM_LINK_PROBE=1 \
	"-DMBEDTLS_CONFIG_FILE=\"$sdk/config/mbedtls_config.h\"" -I"$sdk/third-party/mbedtls/include" \
	-c "$root/tests/$source.cpp" -o "$work/probe.o"
arm-none-eabi-g++ "$@" -nostartfiles --specs=nosys.specs -Wl,--gc-sections,--fatal-warnings,-e,0 \
	"-Wl$link" \
	"$work/probe.o" "$run/output/libmbedtls.a" -o "$work/link-test.elf"
arm-none-eabi-nm --defined-only "$work/link-test.elf" > "$work/symbols"
for fn in $symbols mbedtls_ecp_check_pubkey "$check" mbedtls_sha256; do
	grep -q " T $fn$" "$work/symbols" || { printf 'Missing function %s\n' "$fn" >&2; exit 1; }
done
if grep -Eq ' T mbedtls_(ecdsa_(genkey|sign|write_signature)|ecp_(read_key|gen_key|write_key))' "$work/symbols"; then
	printf 'Unexpected private key operation\n' >&2; exit 1
fi
arm-none-eabi-size "$work/probe.o" "$work/link-test.elf"
awk -F '\t' '$2>max {max=$2} END {if (!max) exit 1; print "Largest reported driver frame:",max,"bytes"}' "$work/probe.su"
