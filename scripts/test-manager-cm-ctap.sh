#!/bin/sh
set -eu
# 固定版ホストエミュレーターと同じ暗号ライブラリを試験用ブリッジにリンクする。
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
: "${PICO_FIDO_DIR:?Set PICO_FIDO_DIR to the prepared host source directory}"
: "${PICO_FIDO_BUILD_DIR:?Set PICO_FIDO_BUILD_DIR to the host build directory}"
: "${SWTPM:?Set SWTPM to the isolated swtpm executable}"
sdk="$PICO_FIDO_DIR/pico-keys-sdk"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
"${CXX:-g++}" -shared -fPIC -std=c++14 -Wall -Wextra -Werror \
	-I"$root/keycore/include" -I"$root/keycore/auth/secret" \
	-isystem "$sdk/third-party/mbedtls/include" \
	-DMBEDTLS_CONFIG_FILE="\"$sdk/config/mbedtls_config.h\"" \
	"$root/tests/manager_cm_ctap_bridge.cpp" "$PICO_FIDO_BUILD_DIR/libmbedtls.a" \
	-o "$work/manager-cm-ctap.so"
python3 "$root/tests/ctap_smoke.py" --emulator "$PICO_FIDO_BUILD_DIR/pico_fido" \
	--swtpm "$SWTPM" --manager-cm-library "$work/manager-cm-ctap.so"
