# 0120・0126・0127の無署名・試験専用ビルド共通部。専用入口で対象を固定してから読む。
ram=
case "$profile/$board/$mode" in
	pico2/pico2/minimal|pico2/pico2/integrated) label="Pico 2 4 MiB" ;;
	sss44-auth/rp2350ss_fg16/integrated) label="SSS44 left FG16 16 MiB" ;;
	sss44-ram/rp2350ss_fg16/integrated) label="SSS44 left FG16 16 MiB RAM editing"; ram=--ram ;;
	*) exit 2 ;;
esac
if [ -n "${SECURE_BOOT_PKEY:-}" ] || [ -n "${KEYCORE_BOARD_DIR:-}" ] ||
	[ -n "${PICO_BOARD_HEADER_DIRS:-}" ] || [ -n "${PICO_BOARD_CMAKE_DIRS:-}" ] ||
	[ -n "${PICO_CONFIG_HEADER_FILES:-}" ] || [ -n "${PICO_FLASH_SIZE_BYTES:-}" ] ||
	[ "${PICO_BOARD:-$board}" != "$board" ] || [ "${PICO_PLATFORM:-rp2350-arm-s}" != rp2350-arm-s ] ||
	[ "${KEYCORE_PICO_BOARD:-$board}" != "$board" ] || [ "${KEYCORE_ENTROPY_EXPERIMENTAL_ROSC:-0}" != 0 ] ||
	[ "${KEYCORE_PICO_FIDO_LOCAL_PRESENCE:-0}" != 0 ] || [ "${KEYCORE_SS44_MANAGER_NCM_PREVIEW:-0}" != 0 ] || \
	[ "${KEYCORE_MANAGER_NCM_PREVIEW:-0}" != 0 ] || [ "${KEYCORE_RESERVE_KEYMAP_FLASH:-0}" != 0 ]; then
	printf 'RP2350 evaluation requires isolated, unsigned Arm firmware\n' >&2
	exit 2
fi
. "$root/scripts/rp2350-build-env.sh"
run=$(mktemp -d "$root/build/$profile-$mode.XXXXXX")
stage="$run/source"
build="$run/output"
python3 scripts/prepare-firmware.py "$PICO_FIDO_DIR" "$stage" "$mode"
python3 scripts/stage-entropy.py "$stage"
python3 scripts/stage-runtime-oom.py "$stage" --recoverable
python3 scripts/stage-runtime-tinycbor.py "$stage"
python3 scripts/stage_pico2.py "$stage" --board "$board" $ram
python3 scripts/reserve-runtime-stack.py --pico2 "$PICO_SDK_PATH/src/rp2_common/pico_crt0/rp2350/memmap_default.ld" "$run/stack.ld"
flags='-DPICO_STACK_SIZE=16384 -DPICO_CORE1_STACK_SIZE=16384 -DPICO_USE_STACK_GUARDS=1'
# 作業コピーの名前と日時で同じUF2の内容が変わらないようにする。
: "${SOURCE_DATE_EPOCH:=$(git log -1 --format=%ct -- keycore scripts)}"
case "$SOURCE_DATE_EPOCH" in ''|*[!0-9]*) printf 'Invalid SOURCE_DATE_EPOCH\n' >&2; exit 2 ;; esac
export SOURCE_DATE_EPOCH
flags="$flags \"-ffile-prefix-map=$root=keycore\" \"-ffile-prefix-map=$PICO_SDK_PATH=pico-sdk\" \"-ffile-prefix-map=$run=evaluation\""
export CFLAGS="$flags -fstack-usage" CXXFLAGS="$flags -fstack-usage" ASMFLAGS="$flags"
cmake -S "$stage" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	-DPICO_BOARD="$board" -DPICO_PLATFORM=rp2350-arm-s -DPICO_TINYUSB_PATH="$PICO_SDK_PATH/lib/tinyusb" \
	-DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF -DFORCE_BUTTON_WAIT=ON -DDEBUG_APDU=0 \
	-DENABLE_EDDSA=OFF -DENABLE_PQC=OFF -DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF \
	-DKEYCORE_ROOT="$root/keycore" -DKEYCORE_RUNTIME_LINKER="$run/stack.ld"
cmake --build "$build"
arm-none-eabi-nm -n "$build/pico_fido.elf" > "$run/firmware.nm"
python3 scripts/check_rp2350_ram.py "$run/firmware.nm" --minimum 32768 16384 16384
python3 scripts/stack-usage.py "$build" --output "$run/stack-usage.json"
python3 scripts/check_pico2.py "$run" "$mode" --board "$board" $ram
# 全検査に合格した組だけを一意の場所にまとめる。通常版にも他の試行にも上書きしない。
out="$run/verified"
mkdir "$out"
cp "$build/pico_fido.elf" "$build/pico_fido.uf2" "$run/report.json" "$run/firmware.nm" "$run/stack-usage.json" "$out/"
(
	cd "$out"
	{
		printf '%s, %s, UNSIGNED EVALUATION ONLY. No OTP key protection. Test credentials only.\n' "$label" "$mode"
		printf 'SOURCE_DATE_EPOCH=%s\n' "$SOURCE_DATE_EPOCH"
		arm-none-eabi-gcc --version | head -1
		picotool version
		picotool info -a pico_fido.uf2
	} > evaluation.txt
	sha256sum pico_fido.elf pico_fido.uf2 report.json firmware.nm stack-usage.json evaluation.txt > SHA256SUMS
	sha256sum -c SHA256SUMS
)
printf '%s evaluation only (no OTP protection): %s\n' "$label" "$out"
