#!/bin/sh
# test-cmse-services.shが専用の一時ディレクトリから呼ぶ。実デバイス向け画像は生成しない。
set -eu
[ "$#" = 1 ] && [ -f protected.o ] && [ -f public.o ] && [ -f deps/libcbor.a ] || exit 2
root=$1
platform="$root/keycore/platform/rp2350"
arm="$root/tests/arm_vault_tls"
testdir="$root/tests/vault_relay"
lib="$PWD/deps/tls/library"
cfg="$root/tests/arm_services/config.h"
g++ -std=c++14 -O2 -Wall -Wextra -Werror -pedantic -I"$MBEDTLS_DIR/include" -I"$root/keycore/include" \
	"$testdir/anchor_peer.cpp" -lssl -lcrypto -lsqlite3 -o peer
set -- -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -mfix-cmse-cve-2021-35465 -Os -std=c++14 \
	-Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables \
	-ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=2048 -nostdlib -Wl,--fatal-warnings,--gc-sections \
	-DKEYCORE_CMSE_SERVICES=1 -DKEYCORE_VAULT_RELAY_ANCHORS=1
secure(){
	arm-none-eabi-g++ -mcmse -DKEYCORE_CMSE_AN505_TEST=1 -DKEYCORE_CMSE_VAULT=1 "-DMBEDTLS_CONFIG_FILE=\"$cfg\"" \
		-I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR" -I"$root/keycore/include" "$@"
}
for role in assertion credential tls; do
	secure "$@" -c "$platform/cmse_$role.cpp" -o "gate-$role.o"
done
secure "$@" -DNDEBUG -isystem "$TINYCBOR_DIR/src" -c "$root/tests/arm_scp03/credential.cpp" -o fido.o
secure "$@" -Wstack-usage=6144 -c "$testdir/secure.cpp" -o service.o
secure "$@" -c "$arm/startup.cpp" -o startup.o
arm-none-eabi-g++ "$@" -c "$testdir/ns.cpp" -o ns.o
arm-none-eabi-g++ "$@" -c "$root/tests/cmse/credential.cpp" -o ns-fido.o
secure "$@" -Wl,--defsym=__keycore_tls_mailbox=0x80020800,--defsym=__keycore_ns_mailbox=0x80020000 \
	-Wl,--section-start=.gnu.sgstubs=0x100fffe0,--cmse-implib,--out-implib=secure-api.o \
	"-T$arm/link.ld" -Wl,--wrap=calloc,--wrap=free service.o startup.o fido.o protected.o \
	gate-tls.o gate-assertion.o gate-credential.o -L"$lib" -Wl,--start-group deps/libcbor.a \
	deps/scp03/libnxp_scp03.a deps/nxp/libnxp_t1.a -lmbedtls -lmbedx509 -lmbedcrypto -lc -lm -lgcc -Wl,--end-group -o secure.elf
arm-none-eabi-g++ "$@" -Wl,--defsym=__data_start=0x80021100 \
	"-T$root/tests/cmse/ns.ld" ns.o ns-fido.o public.o secure-api.o -lc -lgcc -o ns.elf
arm-none-eabi-size -A secure.elf ns.elf | grep -E '^\.(text|bss|data|stack|simulated|owner|gnu.sgstubs)'
python3 "$root/scripts/check_cmse_fp.py" --secure secure.elf ns.elf deps/libcbor.a deps/nxp/libnxp_t1.a \
	deps/scp03/libnxp_scp03.a "$lib/libmbedcrypto.a" "$lib/libmbedx509.a" "$lib/libmbedtls.a"
arm-none-eabi-nm --defined-only secure-api.o > exported
test "$(wc -l < exported)" = 4
for name in keycore_assertion_begin keycore_assertion_poll keycore_credential_poll keycore_tls_step; do
	grep -Eq "^100fff(e[08]|f[08]) A $name$" exported
done
arm-none-eabi-objdump -d -j .gnu.sgstubs secure.elf > veneers
test "$(grep -c '[[:space:]]sg$' veneers)" = 4
arm-none-eabi-objdump -d gate-*.o > gates
test "$(grep -c '[[:space:]]bxns[[:space:]]' gates)" = 4
arm-none-eabi-nm --defined-only secure.elf > symbols
arm-none-eabi-nm --defined-only ns.elf > ordinary
test "$(grep -c 'cmse_access5Entry4busyEvE4held$' symbols)" = 1
test "$(grep -c 'cmse_access6Window7currentEvE8selected$' symbols)" = 1
for name in __wrap_calloc __wrap_free _binary_protected_bin_start mbedtls_ssl_handshake_step \
		mbedtls_ssl_get_peer_cert mbedtls_ssl_set_hostname mbedtls_ssl_close_notify mbedtls_gcm_auth_decrypt \
		mbedtls_pkcs5_pbkdf2_hmac_ext mbedtls_ecdsa_read_signature mbedtls_cipher_cmac \
		nxScp03_AuthenticateChannel phNxpEseProto7816_Transceive cbor_parser_init cbor_encode_byte_string; do
	grep -q " T $name$" symbols
done
grep -q ' T _binary_public_bin_start$' ordinary
if grep -Eq 'protected_bin|mbedtls|cbor_|nxScp|phNxp|__wrap|DeviceKeys|Vault|Manager|Identity|cmse_access' ordinary ||
	grep -Eq ' T (calloc|free|malloc|realloc|_sbrk|snprintf|_write|_read|nxLog)$' symbols ordinary; then
	printf 'Unexpected dependency in services test\n' >&2; exit 1
fi
python3 "$root/tests/arm_stack/placement.py" services "$lib"
