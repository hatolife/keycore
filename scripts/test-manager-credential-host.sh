#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${MBEDTLS_DIR:?Set MBEDTLS_DIR to the pinned public upstream Mbed TLS source}"
: "${MBEDCRYPTO_LIB:?Set MBEDCRYPTO_LIB to libmbedcrypto built from the same source}"
MBEDTLS_DIR=$(CDPATH= cd -- "$MBEDTLS_DIR" && pwd)
# 上流の通常ビルドから生成した暗号ライブラリを使用する。製品用設定の検証とは分ける。
. "$root/scripts/upstream-lock.sh"
if [ "$(git -C "$MBEDTLS_DIR" rev-parse HEAD)" != "$MBEDTLS_REV" ]; then
	printf '%s\n' 'Unexpected Mbed TLS revision' >&2
	exit 1
fi
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
for cxx in g++ clang++; do
	for test in manager_credential manager_credential_auth manager_vault_wrap manager_vault_data manager_history_transfer vault_snapshot_disjoint manager_vault_anchored_snapshot manager_paired_log manager_vault_transition manager_paired_enrollment manager_vault_inventory manager_inventory_document manager_inventory_binding manager_inventory_cm_lookup manager_cm_backend manager_enrollment manager_http_enrollment manager_owner_log manager_owner_anchored_log manager_owner_store secret_lease manager_secret_lifecycle; do
		"$cxx" -DKEYCORE_VAULT_TEST_MBEDTLS=1 -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/include" -I"$root/keycore/auth" -I"$root/keycore/auth/secret" -I"$root/keycore/modules/storage_journal" -I"$root/keycore/modules/configuration" -I"$root/keycore/modules/dynamic_keymap" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$MBEDCRYPTO_LIB" -o "$work/test"
		"$work/test"
		if [ "$test" = manager_history_transfer ] && command -v node >/dev/null 2>&1; then
			node "$root/tests/manager_history_transfer.js" --native "$work/test"
		fi
	done
	for test in oath_vault_record oath_anchored_registry; do
		"$cxx" -DKEYCORE_VAULT_TEST_MBEDTLS=1 -DKEYCORE_OATH_TOTP=1 -DKEYCORE_OATH_HOTP=1 -std=c++14 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie -I"$root/keycore/include" -I"$root/keycore/auth/secret" -I"$root/keycore/auth/oath" -I"$MBEDTLS_DIR/include" "$root/tests/$test.cpp" "$MBEDCRYPTO_LIB" -o "$work/oath-vault"
		"$work/oath-vault"
	done
done
