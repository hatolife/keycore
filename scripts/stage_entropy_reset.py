"""隔離乱数評価版でCTAP Resetの乱数生成を消去前に完了させる。"""


def stage_reset_entropy(fido, replace):
    path = fido / 'fido.c'
    replace(path, 'int scan_files_fido(void) {', 'static int scan_files_fido_checked(bool allow_generation) {')
    # Reset後は不足レコードの再生成を許可しない。
    for condition in (
        '!file_has_data(ef_keydev) && !file_has_data(ef_keydev_enc)',
        '!file_has_data(ef_certdev)', '!file_has_data(ef_counter)',
        '!file_has_data(ef_authtoken)', '!file_has_data(ef_pauthtoken)',
        '!file_has_data(ef_largeblob)', '!file_has_data(ef_dev_state)',
    ):
        indent = '    ' if condition in ('!file_has_data(ef_largeblob)', '!file_has_data(ef_dev_state)') else '        '
        old = f'{indent}if ({condition}) {{\n'
        replace(path, old, old + indent + '    if (!allow_generation) { return PICOKEYS_EXEC_ERROR; }\n')
    replace(path, 'int scan_all(void) {', 'int scan_files_fido(void) { return scan_files_fido_checked(true); }\n\nint scan_all(void) {')
    replace(path, 'int wait_button_pressed(void) {', '#include "reset_fido.inc"\n\nint wait_button_pressed(void) {')
    replace(fido / 'fido.h', 'extern int init_fido(void);', 'extern int init_fido(void);\nint keycore_reset_fido(void);\nvoid keycore_reset_pin_state(void);')
    replace(fido / 'cbor_client_pin.c', 'uint8_t new_pin_mismatches = 0;', '''uint8_t new_pin_mismatches = 0;

void keycore_reset_pin_state(void) {
    stopUsingPinUvAuthToken();
    if (hkey_init) { mbedtls_ecdh_free(&hkey); }
    mbedtls_platform_zeroize(&hkey, sizeof(hkey));
    hkey_init = false;
    new_pin_mismatches = 0;
    user_present_time_limit = 0;
}''')
    replace(fido / 'cbor_reset.c', '''    if (keycore_rng_reseed() != 0) { return CTAP2_ERR_PROCESSING; }
    file_initialize_flash(true);
    if (init_fido() != PICOKEYS_OK) { return CTAP2_ERR_PROCESSING; }''', '    if (keycore_reset_fido() != PICOKEYS_OK) { return CTAP2_ERR_PROCESSING; }')
    # 管理APDUもReset失敗を成功として返さない。
    replace(fido / 'management.c', '    cbor_reset();\n    return SW_OK();', '    if (cbor_reset() != 0) { return SW_EXEC_ERROR(); }\n    return SW_OK();')
