#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${PICO_FIDO_DIR:=$root/third_party/local/pico-fido}"
build="$root/build/auth-host"
# 上流のホスト向けエミュレーションとCTestを利用する。
cmake -S "$PICO_FIDO_DIR" -B "$build" -G Ninja -DENABLE_EMULATION=ON -DENABLE_EDDSA=OFF -DENABLE_PQC=OFF -DPICOKEYS_FETCH_DEPS_ON_DEMAND=OFF
cmake --build "$build"
ctest --test-dir "$build" --output-on-failure --no-tests=error
