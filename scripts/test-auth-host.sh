#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${PICO_FIDO_DIR:=$root/third_party/local/pico-fido}"
mode=${1:-unit}
case "$mode" in
	unit|sanitized|full) ;;
	*) printf 'Usage: %s [unit|sanitized|full]\n' "$0" >&2; exit 2 ;;
esac
build="$root/build/auth-host-$mode"
set --
if [ "$mode" = sanitized ]; then
	set -- '-DCMAKE_C_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie' '-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie' '-DCMAKE_EXE_LINKER_FLAGS=-no-pie'
fi
# 上流のホスト向け構成を利用する。単体試験ではTPM依存の実行本体をビルドしない。
cmake -S "$PICO_FIDO_DIR" -B "$build" -G Ninja -DENABLE_EMULATION=ON -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF -DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF -DCMAKE_BUILD_TYPE=Debug "$@"
if [ "$mode" = full ]; then
	cmake --build "$build"
else
	cmake --build "$build" --target fido_object_provider_test fido_object_authorization_test fido_resident_container_test fido_oath_container_test fido_otp_container_test
fi
ctest --test-dir "$build" --output-on-failure --no-tests=error
printf 'NOT RUN: CTAP end-to-end protocol tests and hardware tests\n'
