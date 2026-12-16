#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned Mbed TLS source}"
MBEDTLS_DIR=$(CDPATH= cd -- "$MBEDTLS_DIR" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for compiler in gcc clang; do
	case "$compiler" in gcc) cxx=g++ ;; clang) cxx=clang++ ;; esac
	for source in md sha1 sha256 sha512 hkdf platform_util; do
		"$compiler" -std=c11 -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$MBEDTLS_DIR/include" -I"$MBEDTLS_DIR/library" -c "$MBEDTLS_DIR/library/$source.c" -o "$work/$source.o"
	done
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/auth/oath" -I"$MBEDTLS_DIR/include" "$root/tests/otp.cpp" "$work"/*.o -o "$work/test"
	"$work/test"
	"$cxx" -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_OATH_TOTP=1 -DKEYCORE_OATH_HOTP=1 '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/auth/oath" -I"$MBEDTLS_DIR/include" "$root/tests/oath_record_hmac.cpp" "$work"/*.o -o "$work/record-test"
	"$work/record-test"
	"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_OATH_TOTP=1 -DKEYCORE_OATH_HOTP=1 '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/auth/oath" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/oath_registry_vault.cpp" "$work/platform_util.o" -o "$work/registry-vault-test"
	"$work/registry-vault-test"
	"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_OATH_TOTP=1 -DKEYCORE_OATH_HOTP=1 '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/include" -I"$root/keycore/auth/oath" -I"$MBEDTLS_DIR/include" "$root/tests/oath_manager_reservation.cpp" "$work/platform_util.o" -o "$work/manager-reservation-test"
	"$work/manager-reservation-test"
	"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_OATH_TOTP=1 -DKEYCORE_OATH_HOTP=1 '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/include" -I"$root/keycore/auth/oath" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/oath_manager_service.cpp" "$work/platform_util.o" -o "$work/manager-service-test"
	"$work/manager-service-test"
	for test in oath_bound_registry oath_bound_manager; do
		"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_OATH_TOTP=1 -DKEYCORE_OATH_HOTP=1 '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/include" -I"$root/keycore/auth/oath" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$work"/*.o -o "$work/$test"
		"$work/$test"
	done
	"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_OATH_TOTP=1 -DKEYCORE_OATH_HOTP=1 '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/include" -I"$root/keycore/auth/oath" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/oath_manager_http.cpp" "$work"/*.o -o "$work/manager-http-test"
	"$work/manager-http-test"
	if [ -n "${KEYCORE_CHROMIUM:-}" ]; then
		python3 "$root/tests/test_oath_service_browser.py" "$work/manager-http-test"
	fi
	"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/include" -I"$root/keycore/auth/oath" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$root/tests/oath_paired_data_codec.cpp" "$work/platform_util.o" -o "$work/paired-codec-test"
	"$work/paired-codec-test"
	for mode in 6kro nkro-fido; do
		set -- -DSS44_LOCAL_CAPTURE_PREVIEW=1 -DSS44_OATH_HID_PREVIEW=1
		if [ "$mode" = nkro-fido ]; then set -- "$@" -DSS44_FIDO_LOCAL_PRESENCE=1 -DSS44_NKRO_PREVIEW=1; fi
		for module in debounce keyboard_hid layer layer_tap matrix mod_tap split tap_hold nkro; do set -- "$@" "-I$root/keycore/modules/$module"; done
		"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -DKEYCORE_OATH_TOTP=1 -DKEYCORE_OATH_HOTP=1 '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/include" -I"$root/keycore/auth/oath" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$@" "$root/keyboards/ss44/test_oath_cycle.cpp" "$work/platform_util.o" -o "$work/oath-cycle-test"
		"$work/oath-cycle-test"
		for flags in 00 10 01 11; do
			for via_layer in 0 1; do
				if [ "$via_layer" = 1 ] && [ "$flags" != 10 ] && [ "$flags" != 01 ]; then continue; fi
				"$cxx" -std=c++14 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie "-DKEYCORE_OATH_TOTP=${flags%?}" "-DKEYCORE_OATH_HOTP=${flags#?}" '-DMBEDTLS_CONFIG_FILE="keycore_otp_config.h"' -I"$root/tests/oath" -I"$root/keycore/include" -I"$root/keycore/auth/oath" -I"$root/keycore/auth/secret" -I"$MBEDTLS_DIR/include" "$@" "-DSS44_OATH_LAYER_TEST=$via_layer" -DKEYCORE_OATH_HID=1 -I"$root/tests/fake" -I"$root/keycore/auth" -I"$root/keycore/platform/rp2040" -I"$root/keycore/modules/storage_journal" "$root/keyboards/ss44/test_oath_usb_runtime.cpp" "$root/keycore/auth/usb_save_hooks.cpp" "$root/keycore/auth/usb_generation.cpp" "$work"/*.o -o "$work/oath-usb-runtime-test"
				"$work/oath-usb-runtime-test"
			done
		done
	done
done
