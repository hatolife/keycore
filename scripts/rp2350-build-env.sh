# 固定版を再取得せずローカルで照合し、RP2350の評価用ツールを選ぶ。
cd "$root"
PICO_FIDO_DIR=$(CDPATH= cd -- "${PICO_FIDO_DIR:-third_party/local/pico-fido}" && pwd)
PICO_SDK_PATH=$(CDPATH= cd -- "${PICO_SDK_PATH:-third_party/local/pico-sdk}" && pwd)
export PICO_SDK_PATH
. "$root/scripts/upstream-lock.sh"
. "$root/scripts/verify-upstream.sh"
verify_upstream_checkout "$PICO_FIDO_DIR" "$PICO_FIDO_REV"
verify_upstream_checkout "$PICO_FIDO_DIR/pico-keys-sdk" "$PICO_KEYS_REV"
verify_upstream_checkout "$PICO_SDK_PATH" "$PICO_SDK_REV"
verify_upstream_checkout "$PICO_FIDO_DIR/pico-keys-sdk/third-party/mbedtls" "$MBEDTLS_REV"
verify_upstream_checkout "$PICO_FIDO_DIR/pico-keys-sdk/third-party/tinycbor" "$TINYCBOR_REV"
verify_upstream_checkout "$PICO_SDK_PATH/lib/tinyusb" "$TINYUSB_REV"
verify_upstream_checkout third_party/local/picotool "$PICOTOOL_REV"
python3 scripts/verify-upstream-archive.py --fido "$PICO_FIDO_DIR" --sdk "$PICO_SDK_PATH" --picotool third_party/local/picotool
# setupで生成した固定版を使う。SDKからの再取得は不要。
[ -x build/picotool-install/bin/picotool ] && [ -x build/pioasm-install/bin/pioasm ] || {
	printf 'Run sh scripts/build-wsl.sh setup first\n' >&2; exit 1;
}
export CMAKE_PREFIX_PATH="$root/build/picotool-install:$root/build/pioasm-install"
export PATH="$root/build/picotool-install/bin:$root/build/pioasm-install/bin:$PATH"
picotool version | grep -Eq '^picotool v2\.1\.1 ' || { printf 'Unexpected picotool version\n' >&2; exit 1; }
export CMAKE_POLICY_VERSION_MINIMUM=3.5
unset PICOTOOL_FORCE_FETCH_FROM_GIT PICOTOOL_FETCH_FROM_GIT_PATH
