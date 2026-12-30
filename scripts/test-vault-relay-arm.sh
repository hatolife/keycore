#!/bin/sh
# test-vault-tls-arm.shから試験専用の一時ディレクトリ内で呼ぶ。
set -eu
umask 077
ulimit -c 0
if [ "$#" -ne 3 ] || [ ! -f build/library/libmbedtls.a ]; then
	printf 'Use sh scripts/test-vault-tls-arm.sh --relay\n' >&2
	exit 2
fi
root=$1
lib=$2
mode=$3
testdir="$root/tests/vault_relay"
arm="$root/tests/arm_vault_tls"
set -- -mcpu=cortex-m33 -mthumb -mfloat-abi=softfp -mfpu=fpv5-sp-d16 -mfix-cmse-cve-2021-35465 -Os -std=c++14 \
	-Wall -Wextra -Werror -fno-rtti -fno-exceptions -ffreestanding -fno-unwind-tables -fno-asynchronous-unwind-tables \
	-ffunction-sections -fdata-sections -fstack-usage -Wstack-usage=6144 -nostdlib -Wl,--fatal-warnings,--gc-sections
if [ "$mode" = concurrent ]; then
	set -- "$@" -DKEYCORE_VAULT_RELAY_ANCHORS=1
	g++ -std=c++14 -O2 -Wall -Wextra -Werror -pedantic -I"$MBEDTLS_DIR/include" -I"$root/keycore/include" \
		"$testdir/anchor_peer.cpp" -lssl -lcrypto -lsqlite3 -o peer
elif [ "$mode" != relay ]; then
	exit 2
fi
compile_secure(){
	arm-none-eabi-g++ -mcmse -DKEYCORE_CMSE_AN505_TEST=1 -DKEYCORE_CMSE_VAULT=1 "-DMBEDTLS_CONFIG_FILE=\"$arm/config.h\"" \
		-I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR" -I"$root/keycore/include" "$@"
}
compile_secure "$@" -c "$testdir/secure.cpp" -o service.o
compile_secure "$@" -c "$root/keycore/platform/rp2350/cmse_tls.cpp" -o gate.o
compile_secure "$@" -c "$arm/startup.cpp" -o startup.o
arm-none-eabi-g++ "$@" -c "$testdir/ns.cpp" -o ns.o
compile_secure "$@" -Wl,--defsym=__keycore_tls_mailbox=0x80020800 \
	-Wl,--section-start=.gnu.sgstubs=0x100fffe0,--cmse-implib,--out-implib=secure-api.o \
	"-T$arm/link.ld" -Wl,--wrap=calloc,--wrap=free service.o gate.o startup.o -L"$lib" \
	-Wl,--start-group -lmbedtls -lmbedx509 -lmbedcrypto -lc -lm -lgcc -Wl,--end-group -o secure.elf
arm-none-eabi-g++ "$@" -Wl,--defsym=__data_start=0x80021100 \
	"-T$root/tests/cmse/ns.ld" ns.o secure-api.o -lc -lgcc -o ns.elf
arm-none-eabi-size -A secure.elf ns.elf | grep -E '^\.(text|bss|data|stack|simulated|owner|gnu.sgstubs)'
arm-none-eabi-objdump -d gate.o > gate.dis
test "$(grep -c '[[:space:]]bxns[[:space:]]' gate.dis)" = 1
for i in $(seq 0 15); do
	test "$(grep -c "vmov.f32[[:space:]]*s$i," gate.dis)" = 1
done
arm-none-eabi-nm --defined-only secure-api.o > exported
test "$(wc -l < exported)" = 1
grep -qx '100fffe0 A keycore_tls_step' exported
arm-none-eabi-objdump -d -j .gnu.sgstubs secure.elf > veneers
test "$(grep -c '[[:space:]]sg$' veneers)" = 1
arm-none-eabi-nm --defined-only secure.elf > symbols
arm-none-eabi-nm --defined-only ns.elf > ordinary
for fn in __wrap_calloc __wrap_free mbedtls_ssl_handshake_step mbedtls_ssl_get_peer_cert \
		mbedtls_ssl_close_notify mbedtls_gcm_auth_decrypt mbedtls_pkcs5_pbkdf2_hmac_ext; do
	grep -q " T $fn$" symbols
done
grep -qx '100fffe0 A keycore_tls_step' ordinary
if grep -Eq 'mbedtls|Vault|DeviceKeys|Manager|__wrap|Secure|Identity' ordinary ||
	grep -Eq ' T (calloc|malloc|realloc|free|_sbrk|snprintf|_write|_read)$' symbols ordinary; then
	printf 'Unexpected symbols in CMSE test\n' >&2; exit 1
fi
python3 "$root/tests/arm_stack/placement.py" "$mode" "$lib"
if [ "$mode" = concurrent ]; then
	grep -q ' T mbedtls_ssl_set_hostname$' symbols
	python3 "$testdir/client.py" --arm --anchors ./peer
else
	python3 "$testdir/client.py" --arm
fi
