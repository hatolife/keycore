#!/bin/sh
# NXPのAESKeyセッションをOpenSSLの模擬チップと照合する。
set -eu
umask 077
ulimit -c 0
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to the matching host libmbedcrypto.a}"
: "${NXP_PLUG_TRUST_DIR:?Set NXP_PLUG_TRUST_DIR to NXP/plug-and-trust 7102413e0457d3dfa4fc4be686ca8ec50bd9f5e2}"
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
python3 "$root/scripts/stage_nxp_scp03.py" "$NXP_PLUG_TRUST_DIR" "$work/nxp"
# 認証処理に固定乱数や機密ログを持ち込まない。入力の改変も構成前に拒否する。
cp -R "$work/nxp" "$work/changed"
cp "$NXP_PLUG_TRUST_DIR/fsl_sss_ftr.h" "$work/changed/"
printf '\n' >> "$work/changed/hostlib/hostLib/inc/nxScp03_Const.h"
if python3 "$root/scripts/stage_nxp_scp03.py" "$work/changed" "$work/invalid" >"$work/output" 2>&1 ||
	! grep -q 'Unexpected NXP input: hostlib/hostLib/inc/nxScp03_Const.h' "$work/output"; then
	printf 'Input validation failed\n' >&2; exit 1
fi
anchor=OFF
if [ "$#" -eq 1 ] && [ "$1" = --anchor ]; then
	anchor=ON
	TINYCBOR_DIR=$(CDPATH= cd -- "${TINYCBOR_DIR:-$MBEDTLS_DIR/../tinycbor}" && pwd)
	export TINYCBOR_DIR
	verify_upstream_checkout "$TINYCBOR_DIR" "$TINYCBOR_REV"
	mkdir "$work/anchor"
	(cd "$work/anchor" && python3 "$root/tests/anchor_tls_credentials.py")
elif [ "$#" -ne 0 ]; then
	printf 'Usage: sh scripts/test-se050-scp03.sh [--anchor]\n' >&2; exit 2
fi
for cc in gcc clang; do
	if [ "$cc" = gcc ]; then cxx=g++; else cxx=clang++; fi
	cmake -S "$root/tests/nxp_scp03" -B "$work/$cc" -G Ninja -DNXP_SOURCE="$work/nxp" \
		-DKEYCORE_TEST_ELEMENT_ANCHOR="$anchor" -DCMAKE_C_COMPILER="$cc" -DCMAKE_CXX_COMPILER="$cxx" -DCMAKE_BUILD_TYPE=Debug
	cmake --build "$work/$cc"
	nm -A -u "$work/$cc/libnxp_scp03.a" > "$work/undefined"
	if grep -Eq ' U (printf|puts|nxLog[^ ]*|vprintf|fprintf|fwrite|malloc|calloc|realloc|free)(@|$)' "$work/undefined" ||
		grep -Eq '[.]c[.]o: +U memcmp$' "$work/undefined" ||
		[ "$(grep -Ec '[.]c[.]o: +U mbedtls_ct_memcmp$' "$work/undefined")" -ne 2 ]; then
		printf 'Unexpected crypto dependency\n' >&2; exit 1
	fi
	"$work/$cc/t1/t1_host"
	"$work/$cc/scp03_host"
	python3 "$root/tests/se050_enrollment.py" --pair | "$work/$cc/se050_device"
	if [ "$anchor" = ON ]; then
		(cd "$work/anchor" && python3 "$root/tests/se050_enrollment.py" | timeout 90 "$work/$cc/element_anchor_tls" "$cc")
		(cd "$work/anchor" && python3 "$root/tests/assertion_tls.py" "$work/$cc/assertion_tls" "$cc")
		(cd "$work/anchor" && timeout 180 python3 "$root/tests/credential_tls.py" "$work/$cc/credential_tls" "$cc")
	fi
done
