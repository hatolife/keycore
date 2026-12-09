#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${PICO_FIDO_DIR:?Set PICO_FIDO_DIR to the pinned public upstream source}"
: "${SWTPM:?Set SWTPM to the isolated swtpm executable}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
# 固定上流の製品ステージからホスト用コピーを作る。故障注入を製品にはリンクしない。
python3 "$root/scripts/prepare-firmware.py" "$PICO_FIDO_DIR" "$work/product" minimal
python3 "$root/scripts/stage-runtime-oom.py" "$work/product" --host
python3 "$root/scripts/stage-runtime-memory.py" "$work/product" --tinycbor-only
python3 "$root/scripts/prepare-host-emulator.py" "$work/product" "$work/emulator" --minimal
cat >> "$work/emulator/CMakeLists.txt" <<'CMAKE'
target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/../tests/runtime_oom_wrap.c")
target_link_options(pico_fido PRIVATE -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc -Wl,--export-dynamic-symbol=cbor_make_credential,--export-dynamic-symbol=cbor_get_assertion,--export-dynamic-symbol=credential_load,--export-dynamic-symbol=_cbor_value_dup_string,--export-dynamic-symbol=cmd_authenticate,--export-dynamic-symbol=cbor_config,--export-dynamic-symbol=cbor_client_pin)
target_link_libraries(pico_fido PRIVATE dl)
CMAKE
# 追加引数でローカルの依存ライブラリの場所を指定できる。
cmake -S "$work/emulator" -B "$work/build" -G Ninja -DENABLE_EMULATION=ON -DENABLE_OATH_APP=OFF -DENABLE_OTP_APP=OFF -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF -DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF -DKEYCORE_ROOT="$root/keycore" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS="${CFLAGS:-} -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie" -DCMAKE_CXX_FLAGS="${CXXFLAGS:-} -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie" -DCMAKE_EXE_LINKER_FLAGS="${LDFLAGS:-} -no-pie" "$@"
cmake --build "$work/build" --target pico_fido
# stdbufを使う隔離エミュレーターは終了シグナルで停止するため、リーク検査は別試験とする。
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}detect_leaks=0:verify_asan_link_order=0" UBSAN_OPTIONS="${UBSAN_OPTIONS:+$UBSAN_OPTIONS:}halt_on_error=1" python3 "$root/tests/ctap_runtime_oom.py" --emulator "$work/build/pico_fido" --swtpm "$SWTPM"
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}detect_leaks=0:verify_asan_link_order=0" UBSAN_OPTIONS="${UBSAN_OPTIONS:+$UBSAN_OPTIONS:}halt_on_error=1" python3 "$root/tests/ctap_smoke.py" --emulator "$work/build/pico_fido" --swtpm "$SWTPM"
