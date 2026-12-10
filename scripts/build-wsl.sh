#!/bin/sh
set -eu

usage(){
	cat <<'USAGE'
Usage: sh build-wsl.sh [--repo DIR] [--install-deps] [--jobs N] [setup|basic|all|m4|m4-memory]
  setup          固定依存とホストツールのみ構築する。
  basic          Pico minimal/integrated、SS44共通UF2と比較用master/slaveを生成する（既定）。
  all            basicにPico通常キー承認・分割、SS44予約/v2/48KiB、Manager NCM評価版、SS44初期統合版を追加する。
  m4             SS44のM4全入力拡張・可変長履歴評価版のみ生成する。
  m4-memory      M4の実行時RAM計測版のみ生成する。
  --repo DIR     KeyCoreの既存作業ツリーを指定する。
  --install-deps aptでビルド依存を導入する（sudoを使用する）。
  --jobs N       CMake/Ninjaの最大並列数を指定する。
USAGE
}
fail(){ printf 'ERROR: %s\n' "$*" >&2; exit 1; }
step(){ printf '\n== %s ==\n' "$*"; }
is_repo(){ [ -f "$1/scripts/build-auth.sh" ] && [ -f "$1/scripts/fetch-upstream.sh" ] && [ -f "$1/scripts/upstream-lock.sh" ]; }
main(){
	mode=basic
	mode_set=0
	repo=
	install_deps=0
	while [ "$#" -gt 0 ]; do
		case "$1" in
			-h|--help) usage; return 0 ;;
			--repo) [ "$#" -ge 2 ] || fail '--repo requires a directory'; repo=$2; shift ;;
			--install-deps) install_deps=1 ;;
			--jobs) [ "$#" -ge 2 ] || fail '--jobs requires a number'; case "$2" in ''|*[!0-9]*) fail 'Invalid jobs' ;; esac; [ "$2" -gt 0 ] || fail 'Invalid jobs'; export CMAKE_BUILD_PARALLEL_LEVEL="$2"; shift ;;
			setup|basic|all|m4|m4-memory) [ "$mode_set" = 0 ] || fail 'Specify only one build mode'; mode=$1; mode_set=1 ;;
			*) usage >&2; fail "Unknown argument: $1" ;;
		esac
		shift
	done
	# ダウンロードしたスクリプトでもリポジトリ内に配置した場合でも実行できるようにする。
	if [ -z "$repo" ]; then
		script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
		if is_repo "$PWD"; then repo=$PWD;
		elif is_repo "$script_dir"; then repo=$script_dir;
		elif is_repo "$script_dir/.."; then repo=$script_dir/..;
		else fail 'Run from the KeyCore root or specify --repo DIR'; fi
	fi
	cd "$repo" || fail "Cannot enter $repo"
	root=$(pwd -P)
	is_repo "$root" || fail 'Not a KeyCore checkout'
	# 親リポジトリのHEADをKeyCoreの生成元として記録しない。
	[ "$(git -C "$root" rev-parse --show-toplevel 2>/dev/null)" = "$root" ] || fail 'Not a KeyCore Git worktree root'
	cd "$root"
	# aptの実行は明示指定された場合に限定する。
	if [ "$install_deps" = 1 ]; then
		step 'Install build dependencies'
		sudo apt-get update
		sudo apt-get install -y --no-install-recommends ca-certificates git build-essential cmake ninja-build python3 util-linux gcc-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib
	fi
	for cmd in git cmake ninja python3 cc c++ arm-none-eabi-gcc arm-none-eabi-g++ sha256sum; do
		command -v "$cmd" >/dev/null 2>&1 || fail "Missing tool: $cmd (see --install-deps)"
	done
	case "$mode" in
		all|m4|m4-memory) command -v flock >/dev/null 2>&1 || fail 'Missing tool: flock (see --install-deps)' ;;
	esac
	# 呼び出し元の実験構成を引き継がず、既知のビルド構成を生成する。
	unset KEYCORE_PICO_FIDO_LOCAL_PRESENCE KEYCORE_RUNTIME_STACK_EVALUATION KEYCORE_RUNTIME_MEMORY_EVALUATION KEYCORE_STACK_USAGE_REPORT KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW KEYCORE_SS44_COMPACT_HISTORY_PREVIEW KEYCORE_SS44_MANAGER_NCM_PREVIEW KEYCORE_BOARD_DIR KEYCORE_PICO_BOARD KEYCORE_SS44_UNIFIED KEYCORE_SS44_NKRO_PREVIEW KEYCORE_SS44_COMBO_MACRO_PREVIEW KEYCORE_ENTROPY_EXPERIMENTAL_ROSC KEYCORE_SPLIT_RAW_EVIDENCE KEYCORE_EXTERNAL_RAM_CONFIG KEYCORE_EXTERNAL_FLASH_RESTORE KEYCORE_SS44_CONFIG_APPROVAL_STYLE KEYCORE_SS44_CONFIG_APPROVAL_SOURCE KEYCORE_SS44_APPROVAL_SAVE_PREVIEW KEYCORE_SS44_CONFIG_NOTICE KEYCORE_SS44_TAP_DANCE_PREVIEW KEYCORE_SS44_HISTORY48_PREVIEW KEYCORE_SS44_FIDO_LOCAL_PRESENCE KEYCORE_EXPERIMENTAL_RESERVED_PORT KEYCORE_EXPERIMENTAL_USB_COMPLETION KEYCORE_EXPERIMENTAL_SAVE_WRITE KEYCORE_MANAGER_NCM_PREVIEW KEYCORE_MANAGER_NCM_AUTO_START KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC KEYCORE_RESERVE_KEYMAP_FLASH
	unset PICOTOOL_FORCE_FETCH_FROM_GIT PICOTOOL_FETCH_FROM_GIT_PATH
	# CMake 4と旧Mbed TLSの互換性を指定し、固定SDKには変更を加えない。
	export CMAKE_POLICY_VERSION_MINIMUM=3.5
	export PICO_FIDO_DIR="$root/third_party/local/pico-fido"
	export PICO_SDK_PATH="$root/third_party/local/pico-sdk"
	export CMAKE_PREFIX_PATH="$root/build/picotool-install:$root/build/pioasm-install"
	export PATH="$root/build/picotool-install/bin:$root/build/pioasm-install/bin:$PATH"
	step 'KeyCore revision / toolchain'
	build_revision=$(git rev-parse HEAD)
	printf '%s\n' "$build_revision"
	git status --short
	cmake --version
	c++ --version
	arm-none-eabi-gcc --version
	python3 --version
	step 'Fetch and verify pinned upstream'
	sh scripts/fetch-upstream.sh
	step 'Build picotool'
	cmake -S third_party/local/picotool -B build/picotool -G Ninja -DCMAKE_BUILD_TYPE=Release -DPICO_SDK_PATH="$PICO_SDK_PATH" -DPICOTOOL_NO_LIBUSB=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -DCMAKE_INSTALL_PREFIX="$root/build/picotool-install"
	cmake --build build/picotool
	cmake --install build/picotool
	build/picotool-install/bin/picotool version
	step 'Build pioasm'
	# GCC 15のヘッダー依存の変更に対応するため、pioasmだけにcstdintを強制インクルードする。
	cmake -S "$PICO_SDK_PATH/tools/pioasm" -B build/pioasm -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS='-include cstdint' -DCMAKE_INSTALL_PREFIX="$root/build/pioasm-install"
	cmake --build build/pioasm
	cmake --install build/pioasm
	[ -x build/pioasm-install/bin/pioasm ] || fail 'pioasm installation failed'
	[ -f build/pioasm-install/lib/cmake/pioasm/pioasmConfig.cmake ] || fail 'pioasm CMake package is missing'
	if [ "$mode" = setup ]; then step 'Host tools ready'; return 0; fi
	if [ "$mode" = m4 ] || [ "$mode" = m4-memory ]; then
		memory=0
		suffix=
		if [ "$mode" = m4-memory ]; then memory=1; suffix=-memory-evaluation; fi
		step "SS44 M4 unified ($mode, evaluation only)"
		KEYCORE_RUNTIME_MEMORY_EVALUATION="$memory" sh scripts/build-ss44-m4.sh
		m4="build/external-waveshare_rp2040_zero-integrated-unified-nkro-combo-macro-one-shot-override-compact-history-stack16-8$suffix-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm"
		set -- "$m4/pico_fido.uf2"
	else
		step 'Pico minimal / integrated'
		sh scripts/build-auth.sh minimal
		sh scripts/build-auth.sh integrated
		step 'SS44 unified / fixed master / fixed slave'
		build_ss44
		build_ss44 KEYCORE_SS44_UNIFIED=1
		cmake --fresh -S keyboards/ss44/slave -B build/ss44-slave -G Ninja -DPICO_BOARD=waveshare_rp2040_zero -DKEYCORE_ROOT="$root/keycore" -Dpioasm_DIR="$root/build/pioasm-install/lib/cmake/pioasm" -DCMAKE_BUILD_TYPE=Release
		cmake --build build/ss44-slave
		set -- build/pico-minimal/pico_fido.uf2 build/pico-integrated/pico_fido.uf2 build/external-waveshare_rp2040_zero-integrated/pico_fido.uf2 build/external-waveshare_rp2040_zero-integrated-unified/pico_fido.uf2 build/ss44-slave/ss44_slave.uf2
		if [ "$mode" = all ]; then
			step 'Pico local presence (evaluation only)'
			KEYCORE_PICO_FIDO_LOCAL_PRESENCE=1 sh scripts/build-auth.sh integrated
			step 'Pico split'
			cmake --fresh -S keycore/examples/pico-split -B build/pico-split -G Ninja -DPICO_BOARD=pico -Dpioasm_DIR="$root/build/pioasm-install/lib/cmake/pioasm" -DCMAKE_BUILD_TYPE=Release
			cmake --build build/pico-split
			step 'SS44 reserved / split v2 / history48 (experimental)'
			build_ss44 KEYCORE_RESERVE_KEYMAP_FLASH=1
			build_ss44 KEYCORE_RESERVE_KEYMAP_FLASH=1 KEYCORE_SPLIT_RAW_EVIDENCE=1
			build_ss44 KEYCORE_RESERVE_KEYMAP_FLASH=1 KEYCORE_SPLIT_RAW_EVIDENCE=1 KEYCORE_EXTERNAL_RAM_CONFIG=1 KEYCORE_EXTERNAL_FLASH_RESTORE=1 KEYCORE_SS44_APPROVAL_SAVE_PREVIEW=1 KEYCORE_SS44_TAP_DANCE_PREVIEW=1 KEYCORE_SS44_HISTORY48_PREVIEW=1
			history=build/external-waveshare_rp2040_zero-integrated-reserved-split-v2-ram-restore-approval-save-tap-dance-history48
			python3 scripts/reserve-keymap-flash.py verify-history48-update "$history/pico_fido.uf2" "$history/history48-manifest.json"
			step 'SS44 initial unified (evaluation only)'
			sh scripts/build-ss44-initial.sh
			initial=build/external-waveshare_rp2040_zero-integrated-unified-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm
			step 'Manager NCM (evaluation only)'
			KEYCORE_ENTROPY_EXPERIMENTAL_ROSC=1 KEYCORE_MANAGER_NCM_PREVIEW=1 sh scripts/build-auth.sh integrated
			set -- "$@" build/pico-integrated-local-presence/pico_fido.uf2 build/pico-split/pico_split_master.uf2 build/pico-split/pico_split_slave.uf2 build/external-waveshare_rp2040_zero-integrated-reserved/pico_fido.uf2 build/external-waveshare_rp2040_zero-integrated-reserved-split-v2/pico_fido.uf2 "$history/pico_fido.uf2" "$initial/pico_fido.uf2" build/pico-integrated-entropy-evaluation-manager-ncm-preview/pico_fido.uf2
		fi
	fi
	step 'Verify output files and SHA-256'
	for uf2 in "$@"; do [ -s "$uf2" ] || fail "Missing or empty UF2: $uf2"; done
	# 一時ビルド先や過去の生成物を含めず、今回指定した構成だけを記録する。
	sha256sum "$@" > build/wsl-SHA256SUMS
	sha256sum -c build/wsl-SHA256SUMS
	cat build/wsl-SHA256SUMS
	[ "$(git rev-parse HEAD)" = "$build_revision" ] || fail 'KeyCore revision changed during build'
	printf '%s\n' "$build_revision" > build/wsl-keycore-commit.txt
	step 'Collect UF2 files'
	collect_uf2 "$@"
	printf '\nBuild complete: %s (%s UF2 files)\n' "$mode" "$#"
	printf 'Host tests, USB hardware tests and firmware flashing are not performed.\n'
}

collect_uf2(){ (
	# 今回の構成だけを集約し、前回の生成物と混在させない。
	mkdir -p build/uf2
	revision=$build_revision
	short_revision=$(git rev-parse --short=7 "$revision")
	stamp=$(TZ=JST-9 date +%Y%m%d-%H%M%S)
	out="build/uf2/$stamp.$short_revision"
	[ ! -e "$out" ] || fail "UF2 output already exists: $out"
	stage=$(mktemp -d build/uf2/.pending.XXXXXX)
	# 失敗時は未完成の集約先だけを削除する。
	trap 'rm -rf -- "$stage"' 0
	for uf2 in "$@"; do
		case "$uf2" in
			build/pico-minimal/pico_fido.uf2) name=keycore-pico-minimal.uf2 ;;
			build/pico-integrated/pico_fido.uf2) name=keycore-pico-integrated.uf2 ;;
			build/pico-integrated-local-presence/pico_fido.uf2) name=keycore-pico-local-presence-evaluation.uf2 ;;
			build/external-waveshare_rp2040_zero-integrated/pico_fido.uf2) name=keycore-ss44-master-fixed.uf2 ;;
			build/external-waveshare_rp2040_zero-integrated-unified/pico_fido.uf2) name=keycore-ss44-unified.uf2 ;;
			build/ss44-slave/ss44_slave.uf2) name=keycore-ss44-slave-fixed.uf2 ;;
			build/pico-split/pico_split_master.uf2) name=keycore-pico-split-master.uf2 ;;
			build/pico-split/pico_split_slave.uf2) name=keycore-pico-split-slave.uf2 ;;
			build/external-waveshare_rp2040_zero-integrated-reserved/pico_fido.uf2) name=keycore-ss44-master-reserved-experimental.uf2 ;;
			build/external-waveshare_rp2040_zero-integrated-reserved-split-v2/pico_fido.uf2) name=keycore-ss44-master-split-v2-experimental.uf2 ;;
			build/external-waveshare_rp2040_zero-integrated-reserved-split-v2-ram-restore-approval-save-tap-dance-history48/pico_fido.uf2) name=keycore-ss44-master-history48-experimental.uf2 ;;
			build/external-waveshare_rp2040_zero-integrated-unified-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm/pico_fido.uf2) name=keycore-ss44-initial-unified-evaluation.uf2 ;;
			build/external-waveshare_rp2040_zero-integrated-unified-nkro-combo-macro-one-shot-override-compact-history-stack16-8-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm/pico_fido.uf2) name=keycore-ss44-m4-unified-evaluation.uf2 ;;
			build/external-waveshare_rp2040_zero-integrated-unified-nkro-combo-macro-one-shot-override-compact-history-stack16-8-memory-evaluation-reserved-split-v2-ram-restore-approval-save-operation-tap-dance-history48-local-presence-manager-ncm/pico_fido.uf2) name=keycore-ss44-m4-unified-memory-evaluation.uf2 ;;
			build/pico-integrated-entropy-evaluation-manager-ncm-preview/pico_fido.uf2) name=keycore-pico-manager-ncm-entropy-evaluation.uf2 ;;
			*) fail "Unknown UF2 configuration: $uf2" ;;
		esac
		[ ! -e "$stage/$name" ] || fail "Duplicate UF2 output: $name"
		cp "$uf2" "$stage/$name"
		cmp -s "$uf2" "$stage/$name" || fail "UF2 copy verification failed: $name"
		if [ "$name" = keycore-ss44-m4-unified-evaluation.uf2 ] || [ "$name" = keycore-ss44-m4-unified-memory-evaluation.uf2 ]; then
			# 生成元のコミットと今回のビルド対象を照合する。
			[ -s "${uf2%/*}/keycore-commit.txt" ] || fail 'Missing M4 build revision'
			[ "$(cat "${uf2%/*}/keycore-commit.txt")" = "$revision" ] || fail 'M4 build revision mismatch'
			# 実機検証に必要な診断資料も同じ生成元から集約する。
			reports='history48-manifest.json size.json elf-size.json stack-usage.json source-revisions.txt'
			if [ "$name" = keycore-ss44-m4-unified-memory-evaluation.uf2 ]; then
				reports="$reports runtime-memory.elf runtime-memory-sbrk.txt"
				elf=runtime-memory.elf
			else
				reports="$reports firmware.elf"
				elf=firmware.elf
			fi
			for report in $reports; do
				source="${uf2%/*}/$report"
				[ -s "$source" ] || fail "Missing or empty M4 report: $source"
				[ ! -e "$stage/$report" ] || fail "Duplicate M4 report: $report"
				cp "$source" "$stage/$report"
				cmp -s "$source" "$stage/$report" || fail "M4 report copy verification failed: $report"
				printf '%s\t%s\n' "$report" "$source" >> "$stage/source-paths.tsv"
			done
			python3 scripts/reserve-keymap-flash.py verify-history48-update --compact-history "$stage/$name" "$stage/history48-manifest.json"
			python3 scripts/firmware-size.py "$stage/$name" --profile history48 --output "$stage/.size-check.json" > /dev/null
			cmp -s "$stage/.size-check.json" "$stage/size.json" || fail 'M4 UF2 size report mismatch'
			rm "$stage/.size-check.json"
			python3 scripts/elf-size.py "$stage/$elf" --require-runtime-stacks --match-history48-uf2 "$stage/$name" --output "$stage/.elf-size-check.json" > /dev/null
			cmp -s "$stage/.elf-size-check.json" "$stage/elf-size.json" || fail 'M4 ELF report mismatch'
			rm "$stage/.elf-size-check.json"
		fi
		printf '%s\t%s\n' "$name" "$uf2" >> "$stage/source-paths.tsv"
	done
	(
		cd "$stage"
		if [ -f history48-manifest.json ]; then
			set -- ./*.uf2 ./history48-manifest.json ./size.json ./elf-size.json ./stack-usage.json ./source-revisions.txt
			if [ -f runtime-memory.elf ]; then set -- "$@" ./runtime-memory.elf ./runtime-memory-sbrk.txt; else set -- "$@" ./firmware.elf; fi
			sha256sum "$@" > SHA256SUMS
		else
			sha256sum ./*.uf2 > SHA256SUMS
		fi
		sha256sum -c SHA256SUMS
	)
	printf '%s\n' "$revision" > "$stage/keycore-commit.txt"
	git status --porcelain > "$stage/keycore-worktree-status.txt"
	[ "$(git rev-parse HEAD)" = "$revision" ] || fail 'KeyCore revision changed during collection'
	mv -T -- "$stage" "$out"
	trap - 0
	# 最後に成功した集約結果を固定パスから参照できるようにする。
	ln -sfnT "$(basename "$out")" build/uf2/latest
	printf '\nUF2 output: %s/%s\n' "$root" "$out"
	printf 'Latest UF2: %s/build/uf2/latest\n' "$root"
	ls -1 "$out"/*.uf2
); }
build_ss44(){
	env KEYCORE_BOARD_DIR="$root/keyboards/ss44" KEYCORE_PICO_BOARD=waveshare_rp2040_zero "$@" sh scripts/build-auth.sh integrated
}
main "$@"
