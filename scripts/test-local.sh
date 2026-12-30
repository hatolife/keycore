#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$root"
mode=${1:-host}
case "$mode" in
	host|sanitized|all) ;;
	*) printf 'Usage: %s [host|sanitized|all]\n' "$0" >&2; exit 2 ;;
esac
# ブラウザー内だけの成功を、GnuPGとの相互運用として報告しない。
gpg_browser=${KEYCORE_REQUIRE_GPG_BROWSER:-0}
case "$gpg_browser" in
	0) ;;
	1)
		[ "$mode" = all ] && [ -n "${KEYCORE_OPENPGP_PACKAGE:-}" ] || {
			printf '%s\n' 'KEYCORE_REQUIRE_GPG_BROWSER requires all mode and KEYCORE_OPENPGP_PACKAGE' >&2; exit 2;
		}
		for tool in gpg gpgconf; do
			command -v "$tool" >/dev/null 2>&1 || { printf 'Missing tool for browser interoperability: %s\n' "$tool" >&2; exit 2; }
		done
		;;
	*) printf '%s\n' 'KEYCORE_REQUIRE_GPG_BROWSER must be 0 or 1' >&2; exit 2 ;;
esac
# ビルド先を試験構成ごとに分ける。
run_cpp(){
	compiler=$1
	name=$2
	shift 2
	cmake -S . -B "build/test-$name" -G Ninja -DCMAKE_CXX_COMPILER="$compiler" -UKEYCORE_MODULES -DBUILD_TESTING=ON "$@"
	cmake --build "build/test-$name"
	ctest --test-dir "build/test-$name" --output-on-failure --no-tests=error
	KEYCORE_VIAL_HISTORY_DECODER="$root/build/test-$name/keycore_vial_history_decode_tests" python3 tests/test_import_vial_history.py
	python3 tests/test_history_backup_native.py "$root/build/test-$name/keycore_history_backup_codec_tests"
	if command -v node >/dev/null 2>&1; then
		# パイプの前段が失敗しても後段の成功で隠れないようにする。
		(
			exchange=$(mktemp -d)
			trap 'rm -rf "$exchange"' 0
			"$root/build/test-$name/keycore_manager_http_history_ui_tests" --response > "$exchange/response"
			node tests/manager_history_page.js < "$exchange/response"
			node tests/oath_import.js --record > "$exchange/record"
			"$root/build/test-$name/keycore_oath_record_tests" --stdin < "$exchange/record"
		)
	fi
	cmake -S keyboards/ss44 -B "build/test-ss44-$name" -G Ninja -DCMAKE_CXX_COMPILER="$compiler" -UKEYCORE_MODULES -DKEYCORE_ROOT="$root/keycore" "$@"
	cmake --build "build/test-ss44-$name"
	ctest --test-dir "build/test-ss44-$name" --output-on-failure --no-tests=error
	# 既定構成とは別に追加入力モジュールのボード結合を検査する。
	cmake -S keyboards/ss44 -B "build/test-ss44-extensions-$name" -G Ninja -DCMAKE_CXX_COMPILER="$compiler" -DKEYCORE_ROOT="$root/keycore" '-DKEYCORE_MODULES=debounce;keyboard_hid;layer;tap_hold;mod_tap;layer_tap;matrix;split;dynamic_keymap;configuration;storage_journal;tap_dance;nkro;combo;macro;one_shot;key_override' "$@"
	cmake --build "build/test-ss44-extensions-$name"
	ctest --test-dir "build/test-ss44-extensions-$name" --output-on-failure --no-tests=error
	python3 tests/test_history_backup_native.py "$root/build/test-ss44-extensions-$name/ss44_compact_history_port_test" --compact
	if command -v node >/dev/null 2>&1; then
		node tests/input_extensions_image.js --native "$root/build/test-ss44-extensions-$name/ss44_input_extensions_image_test"
	fi
}
if [ "$mode" = host ]; then
	run_cpp "${CXX:-c++}" host '-DCMAKE_CXX_FLAGS=-Wall -Wextra -Werror' '-DCMAKE_EXE_LINKER_FLAGS='
else
	# Linux上のGCC/Clangによる検査。GCCのPIEとASanのアドレス衝突を避ける。
	run_cpp g++ gcc-asan '-DCMAKE_CXX_FLAGS=-Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie' '-DCMAKE_EXE_LINKER_FLAGS=-no-pie'
	run_cpp clang++ clang-asan '-DCMAKE_CXX_FLAGS=-Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer' '-DCMAKE_EXE_LINKER_FLAGS='
fi
python3 tests/test_module_selection.py
if command -v node >/dev/null 2>&1; then
	node tests/password_generator_page.js
	node tests/oath_import.js
	node tests/oath_qr.js
	node tests/oath_manager_client.js
	node tests/oath_manager_ui.js
	node tests/oath_binding_ui.js
	node tests/oath_feature_ui.js
	node tests/entropy_supplier.js
	node tests/entropy_supplier_timeout.js
	node tests/manager_passkeys.js
	node tests/backup_document.js
	node tests/recovery_device_inventory.js
	node tests/recovery_revocation_progress.js
	if [ -n "${KEYCORE_OPENPGP_PACKAGE:-}" ]; then
		node tests/recovery_generated_progress.js
	else
		printf 'SKIP: generated recovery OpenPGP progress (set KEYCORE_OPENPGP_PACKAGE)\n'
	fi
	node tests/history_import_online.js
	node tests/manager_history.js
	node tests/manager_history_edit_page.js
	node tests/manager_history_restore.js
	node tests/manager_history_transfer.js
	node tests/manager_compact_history_page.js
	node tests/manager_configuration_page.js
	node tests/manager_complete_configuration_page.js
	node tests/manager_owner_page.js
	node tests/manager_oath_page.js
	if [ -n "${KEYCORE_OPENPGP_JS:-}" ] && command -v gpg >/dev/null 2>&1 && command -v gpgconf >/dev/null 2>&1; then
		node tests/recovery_crypto.js
	else
		printf 'SKIP: OpenPGP.js interoperability (set KEYCORE_OPENPGP_JS; requires gpg and gpgconf)\n'
	fi
else
	printf 'SKIP: OATH, entropy and backup browser helper tests (requires Node.js)\n'
fi
python3 tests/test_prepare_firmware.py
if [ -n "${PICO_FIDO_DIR:-}" ]; then
	python3 tests/test_attach_reserved_port.py
	python3 tests/test_product_presence.py
	sh scripts/test-stage-entropy-host.sh
else
	printf 'SKIP: fixed upstream staging and product presence (set PICO_FIDO_DIR)\n'
fi
python3 tests/test_stage_tinyusb_save.py
python3 tests/test_stage_tinyusb_ncm.py
python3 tests/test_stage_manager_basic.py
python3 tests/test_stage_ss44_ram.py
python3 tests/test_stage_ss44_unified.py
python3 tests/test_stage_ss44_nkro.py
python3 tests/test_stage_oath_keyboard_endpoint.py
python3 tests/test_import_vial.py
python3 tests/test_manager_tls_registration.py
python3 tests/test_manager_device_trust.py
python3 tests/test_paired_client.py
python3 tests/test_manager_paired_tls_candidate.py
python3 tests/test_config_client.py
python3 tests/test_board_id_client.py
python3 tests/test_bulk_client.py
python3 tests/test_save_client.py
python3 tests/test_save_workflow.py
python3 tests/test_save_workflow_integration.py
python3 tests/test_keymap_history.py
python3 tests/test_keymap_trial.py
python3 tests/test_manager_keymap_trial.py
python3 tests/test_history_diagnostic.py
python3 tests/test_credential_inventory.py
python3 tests/test_recovery_device_inventory.py
python3 tests/test_recovery_device_bindings.py
python3 tests/test_passkey_metadata.py
python3 tests/test_manager_access.py
python3 tests/test_manager_inventory.py
python3 tests/test_metadata_atomic.py
python3 tests/test_inventory_recovery.py
python3 tests/test_manual_inventory.py
python3 tests/test_inventory_replacement.py
python3 tests/test_inventory_times.py
python3 tests/test_inventory_capture.py
python3 tests/test_inventory_bindings.py
python3 tests/test_bound_metadata.py
python3 tests/test_inventory_native_vectors.py
python3 tests/test_manager_bound_inventory.py
python3 tests/test_inventory_rebind.py
python3 tests/test_inventory_vault_roundtrip.py
python3 tests/test_capture_metadata.py
python3 tests/test_credential_catalog.py
python3 tests/test_credential_selection.py
python3 tests/test_password_generator.py
if python3 -c "import importlib.metadata as m, sys; sys.exit(m.version('pykeepass') != '4.2.0')" 2>/dev/null; then
	python3 tests/test_password_vault_candidate.py
else
	printf '%s\n' 'SKIP 0036 PC vault experiment: optional PyKeePass 4.2.0 not available' >&2
fi
python3 tests/test_credential_management_service.py
python3 tests/test_selective_backup.py
python3 tests/test_history_backup_document.py
python3 tests/test_shared_keymap.py
if command -v gpg >/dev/null 2>&1 && command -v gpgconf >/dev/null 2>&1; then
	python3 tests/test_backup_packets.py
	python3 tests/test_backup_openpgp.py
	python3 tests/test_backup_passphrase.py
	python3 tests/test_backup_mixed.py
	python3 tests/test_history_backup_crypto.py
else
	printf 'SKIP: OpenPGP host test (requires gpg and gpgconf)\n'
fi
sh tests/test_verify_upstream.sh
python3 tests/test_verify_upstream_archive.py
python3 tests/test_issue_index.py
python3 tests/test_build_wsl.py
python3 tests/test_build_ss44_initial.py
python3 tests/test_initial_environment.py
python3 tests/test_flash_reservation.py
python3 tests/test_ss44_history_composition.py
python3 tests/test_firmware_size.py
python3 tests/test_elf_size.py
python3 tests/test_verify_ss44_m4_bundle.py
python3 tests/test_stack_usage.py
python3 tests/test_runtime_stack_reservation.py
python3 tests/test_rp2350_ram.py
python3 tests/test_pico2.py
python3 tests/test_sss44.py
python3 tests/test_fg16_auth.py
python3 tests/test_fg16.py
python3 tests/test_anchor_budget.py
python3 tests/test_m4_freeze.py
python3 tests/test_stage_runtime_tinycbor.py
python3 tests/test_runtime_newlib_lock.py
python3 tests/test_stage_runtime_oom.py
python3 scripts/sync_configurator_codec.py --check
python3 scripts/sync_manager_history_ui.py --check
python3 scripts/sync_manager_configuration_ui.py --check
python3 scripts/sync_manager_owner_ui.py --check
python3 scripts/update-issue-index.py --check
if [ "$mode" = all ]; then
	if python3 -c 'import fido2.server' 2>/dev/null; then
		python3 tests/test_webauthn_local_rp.py
	else
		printf '%s\n' 'SKIP: localhost WebAuthn RP (requires python-fido2)'
	fi
	python3 tests/test_configurator.py
	python3 tests/test_key_layout.py
	python3 tests/test_vial_browser.py
	python3 tests/test_online_configurator.py
	python3 tests/test_sss44_online.py build/test-clang-asan/keycore_sss44_ram_tests
	python3 tests/test_recovery_inventory_ui.py
	python3 tests/test_manager_inventory_ui.py
	python3 tests/test_manager_configuration_layout.py
	python3 tests/test_recovery_preview.py
	python3 tests/test_recovery_revocation_ui.py
	python3 tests/test_recovery_device_scope.py
	python3 tests/test_history_backup_preview.py
	if [ -n "${KEYCORE_OPENPGP_PACKAGE:-}" ]; then
		python3 tests/test_recovery_page.py
		python3 tests/test_recovery_revocation_file.py
		if [ "$gpg_browser" = 1 ]; then
			python3 tests/test_recovery_file.py
		else
			python3 tests/test_recovery_file.py --browser-only
			printf '%s\n' 'SKIP: Chromium file:// / GnuPG interoperability (set KEYCORE_REQUIRE_GPG_BROWSER=1)'
		fi
	else
		printf 'SKIP: standalone recovery HTML test (set KEYCORE_OPENPGP_PACKAGE)\n'
	fi
	python3 tests/test_manager_passkey_ui.py
	python3 tests/test_manager_oath_ui.py
	python3 tests/test_manager_history_ui.py
	python3 tests/test_history_restore_ui.py
	python3 tests/test_manager_compact_history_ui.py
	python3 tests/test_manager_http_ui.py build/test-clang-asan/keycore_manager_http_ui_tests
	python3 tests/test_ss44_compact_history_browser.py build/test-ss44-extensions-clang-asan/ss44_compact_history_port_test
else
	printf 'SKIP: browser UI test (use all)\n'
fi
printf 'SKIP: upstream FIDO emulation (scripts/test-auth-host.sh), USB hardware, ARM build\n'
