#!/bin/sh
# 0135。1つの保護側にFIDOと相互TLSを配置するAN505専用の試験。
set -eu
umask 077
ulimit -c 0
[ "$#" = 0 ] || exit 2
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${NXP_PLUG_TRUST_DIR:?Set NXP_PLUG_TRUST_DIR to the pinned NXP checkout}"
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS checkout}"
: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to the host libmbedcrypto.a}"
: "${TINYCBOR_DIR:?Set TINYCBOR_DIR to the pinned TinyCBOR checkout}"
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
verify_upstream_checkout "$TINYCBOR_DIR" "$TINYCBOR_REV"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
python3 "$root/scripts/stage_nxp_scp03.py" "$NXP_PLUG_TRUST_DIR" "$work/nxp-stage"
cmake -S "$root/tests/arm_services" -B "$work/deps" -G Ninja -DNXP_SOURCE="$work/nxp-stage" \
	-DCMAKE_SYSTEM_NAME=Generic -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
	-DCMAKE_C_COMPILER=arm-none-eabi-gcc -DCMAKE_CXX_COMPILER=arm-none-eabi-g++
cmake --build "$work/deps" --target mbedtls nxp_scp03 nxp_t1 cbor
cmake -S "$root/tests/nxp_scp03" -B "$work/host" -G Ninja -DNXP_SOURCE="$work/nxp-stage" \
	-DKEYCORE_TEST_SCP03_VECTOR=ON -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DCMAKE_BUILD_TYPE=Debug
cmake --build "$work/host" --target credential_vector
cd "$work"
timeout 90 python3 "$root/tests/credential_fixture.py" "$work/host/credential_vector"
test "$(wc -c < public.bin)" = 595
test "$(wc -c < protected.bin)" = 7804
for file in protected public; do
	arm-none-eabi-objcopy -I binary -O elf32-littlearm -B arm \
		--rename-section .data=.rodata,alloc,load,readonly,data,contents "$file.bin" "$file.o"
done
sh "$root/tests/arm_services/link.sh" "$root"
python3 "$root/tests/vault_relay/client.py" --arm --anchors ./peer --services
