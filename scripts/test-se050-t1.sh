#!/bin/sh
# 任意依存のNXP T=1を隔離し、テスト用の相手とだけ通信する。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to the matching host libmbedcrypto.a}"
: "${NXP_PLUG_TRUST_DIR:?Set NXP_PLUG_TRUST_DIR to NXP/plug-and-trust 7102413e0457d3dfa4fc4be686ca8ec50bd9f5e2}"
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
python3 "$root/scripts/stage_nxp_t1.py" "$NXP_PLUG_TRUST_DIR" "$work/nxp"
for cc in gcc clang; do
	if [ "$cc" = gcc ]; then cxx=g++; else cxx=clang++; fi
	cmake -S "$root/tests/nxp_t1" -B "$work/$cc" -G Ninja -DNXP_SOURCE="$work/nxp" \
		-DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="$cxx" -DCMAKE_BUILD_TYPE=Debug
	cmake --build "$work/$cc"
	"$work/$cc/t1_host"
done
