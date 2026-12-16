#!/bin/sh
# 0095: Cortex-M0+のリンク容量のみを調べる。起動コード・UF2・共有鍵を生成しない。
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${PICO_FIDO_DIR:=$root/third_party/local/pico-fido}"
: "${MBEDTLS_DIR:=$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls}"
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$MBEDTLS_DIR" "$MBEDTLS_REV"
sdk="$PICO_FIDO_DIR/pico-keys-sdk"
# PICO_KEYS_REV=7c5f4d9b。製品設定が変わったら拒否条件を再評価する。
printf '%s  %s\n' 814a26a476048a7a65347258547b48e1aec9210aebcd5358c15cf0b23e9a0c35 "$sdk/config/mbedtls_config.h" | sha256sum --check -
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# 通常コンパイラの設定を使用。分離したsysrootでのみ追加フラグを指定する。
cflags="-mcpu=cortex-m0plus -mthumb -Os -ffunction-sections -fdata-sections -fstack-usage ${ARM_CFLAGS:-}"
cxxflags="$cflags -std=c++14 -fno-exceptions -fno-rtti -Wall -Wextra -Werror ${ARM_CXXFLAGS:-}"
cat >"$work/paired-eval.h" <<'EOF'
#include "configs/config-suite-b.h"
#undef MBEDTLS_NET_C
#undef MBEDTLS_SSL_CLI_C
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_HAVE_TIME_DATE
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_MS_TIME_ALT
#define MBEDTLS_SSL_KEEP_PEER_CERTIFICATE
EOF
cat >"$work/probe.cpp" <<'EOF'
#include "manager_tls_mbedtls.hpp"
#include "manager_client_time.hpp"
using keycore::ManagerTlsMbedTls;
// 設定差の検査。実時刻がなくても許可を出す代替実装は用意しない。
#if defined(KEYCORE_EVAL)
#if !defined(MBEDTLS_HAVE_TIME_DATE) || !defined(MBEDTLS_SSL_KEEP_PEER_CERTIFICATE)
#error Paired evaluation prerequisites missing
#endif
#else
#if defined(MBEDTLS_HAVE_TIME_DATE) && defined(MBEDTLS_SSL_KEEP_PEER_CERTIFICATE)
#error Review upstream time and peer verification support
#endif
#endif
extern "C" bool keycore_secure_time_probe(mbedtls_x509_crt* cert){
	return ManagerTlsMbedTls::certificateCurrent(cert);
}
extern "C" bool keycore_paired_probe(ManagerTlsMbedTls& tls,mbedtls_x509_crt& cert,mbedtls_pk_context& key,mbedtls_x509_crt& ca,keycore::ManagerClientTime& time,std::uint32_t revision,std::uint64_t ticks,mbedtls_f_rng_t* rng,void* ctx,void* bio,mbedtls_ssl_send_t* send,mbedtls_ssl_recv_t* recv,std::array<std::uint8_t,32>& peer){
	const auto utc=tls.verificationUtc();
	const bool trusted=utc && time.current(revision,ticks,utc);
	if(!trusted || !tls.startPaired(cert,key,ca,trusted,rng,ctx,bio,send,recv)){return false;}
	return tls.handshake()==keycore::ManagerTlsResult::Ready && tls.clientFingerprint(peer);
}
extern "C" {
std::uint8_t keycore_tls_size[sizeof(ManagerTlsMbedTls)];
std::uint8_t keycore_time_size[sizeof(keycore::ManagerClientTime)];
}
EOF
probe(){
	# shellcheck disable=SC2086
	arm-none-eabi-g++ $cxxflags -I"$root/keycore/auth/transport" -I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR" "$@" -c "$work/probe.cpp"
}
probe -DMBEDTLS_CONFIG_FILE="\"$sdk/config/mbedtls_config.h\"" -o "$work/normal.o"
# 通常版では開始関数が常時拒否され、mTLSを呼び出さないことを確認。
if arm-none-eabi-nm -u "$work/normal.o" | grep -q mbedtls_; then
	echo "Unexpected Paired TLS dependency in default probe" >&2
	exit 1
fi
arm-none-eabi-objdump -d --disassemble=keycore_paired_probe "$work/normal.o"
arm-none-eabi-objdump -d --disassemble=keycore_secure_time_probe "$work/normal.o"
probe -DKEYCORE_EVAL -DMBEDTLS_CONFIG_FILE="\"$work/paired-eval.h\"" -o "$work/paired.o"
cmake -S "$MBEDTLS_DIR" -B "$work/build" -G Ninja -DCMAKE_SYSTEM_NAME=Generic \
	-DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY -DCMAKE_C_COMPILER=arm-none-eabi-gcc \
	-DCMAKE_C_FLAGS="$cflags -I$MBEDTLS_DIR -DMBEDTLS_CONFIG_FILE=\\\"$work/paired-eval.h\\\"" \
	-DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF -DMBEDTLS_FATAL_WARNINGS=OFF
cmake --build "$work/build" --target mbedtls mbedx509 mbedcrypto
# 開始・ハンドシェイク・公開指紋確認だけを参照する、実行不能なリンク測定専用ELF。
# shellcheck disable=SC2086
arm-none-eabi-gcc $cflags -nostartfiles -nostdlib -Wl,--entry=keycore_paired_probe,--gc-sections \
	"$work/paired.o" -L"$work/build/library" ${ARM_LDFLAGS:-} -Wl,--start-group \
	-lmbedtls -lmbedx509 -lmbedcrypto -lc -lm -lnosys -lgcc -Wl,--end-group -o "$work/measurement.elf"
arm-none-eabi-nm "$work/measurement.elf" | grep ' T mbedtls_ssl_handshake_step$'
arm-none-eabi-nm "$work/measurement.elf" | grep ' T mbedtls_ssl_get_peer_cert$'
arm-none-eabi-nm -S --radix=d "$work/paired.o" | grep -E ' B keycore_(tls|time)_size$'
arm-none-eabi-size "$work/normal.o" "$work/paired.o" "$work/measurement.elf"
echo 'LINK ONLY: no boot target, real device time, heap, runtime, USB or product activation.'
