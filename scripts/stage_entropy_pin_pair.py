"""隔離評価版のPINとデバイス鍵を一組として保存する。"""


def stage_pin_pair(fido, replace):
    path = fido / 'files.h'
    replace(path, '#define EF_DEV_STATE    0x1103', '#define EF_DEV_STATE    0x1103\n#define EF_KEYCORE_PIN_PAIR 0x1104')
    path = fido / 'files.c'
    line = next(line for line in path.read_text().splitlines() if '{ .fid = EF_PIN,' in line)
    replace(path, line, line + '\n' + line.replace('EF_PIN,', 'EF_KEYCORE_PIN_PAIR,').replace('// PIN', '// KeyCore PIN pair journal'))
    path = fido / 'fido.h'
    replace(path, 'int keycore_store_pin_wrapped_key(const uint8_t keydev[32], const uint8_t pin_token[32]);', '''int keycore_prepare_pin_wrapped_key(const uint8_t keydev[32], const uint8_t pin_token[32], uint8_t wrapped[61]);
int keycore_commit_pin_pair(const uint8_t pin[35], const uint8_t wrapped[61]);
bool keycore_pin_storage_available(void);''')
    path = fido / 'fido.c'
    replace(path, 'int keycore_store_pin_wrapped_key(const uint8_t keydev[32], const uint8_t pin_token[32]) {\n    uint8_t wrapped[61] = { 0x03 };', 'int keycore_prepare_pin_wrapped_key(const uint8_t keydev[32], const uint8_t pin_token[32], uint8_t wrapped[61]) {\n    wrapped[0] = 0x03;')
    replace(path, '''    if (ret == PICOKEYS_OK) {
        ret = file_put_data(ef_keydev, CONST_BYTE_ARRAY(wrapped, sizeof(wrapped)));
    }
    mbedtls_platform_zeroize(wrapped, sizeof(wrapped));
    if (ret == PICOKEYS_OK) { flash_commit(); keydev_unlocked = true; }
    return ret;
}''', '''    if (ret != PICOKEYS_OK) { mbedtls_platform_zeroize(wrapped, 61); }
    return ret;
}

#include "pin_pair.inc"''')
    replace(path, '    file_scan_flash();\n    return scan_files_fido();', '    file_scan_flash();\n    if (keycore_recover_pin_pair() != PICOKEYS_OK) { return PICOKEYS_EXEC_ERROR; }\n    return scan_files_fido();')
    replace(path, 'return fido_init_ok && keycore_rng_available() == 0;', 'return fido_init_ok && keycore_pin_storage_available() && keycore_rng_available() == 0;')
    path = fido / 'management.c'
    replace(path, 'if (keycore_rng_available() != 0)', 'if (!keycore_pin_storage_available() || keycore_rng_available() != 0)', 2)
    path = fido / 'cbor_client_pin.c'
    replace(path, 'static int initialize(void) {', '''static void keycore_refresh_pin_token_views(void) {
    paut.data = file_get_data(ef_authtoken);
    paut.len = file_get_size(ef_authtoken);
    file_t *persistent = file_search_by_fid(EF_PAUTHTOKEN, NULL, SPECIFY_EF);
    ppaut.data = file_get_data(persistent);
    ppaut.len = file_get_size(persistent);
    fido_object_authorization_session_invalidate();
}

static int initialize(void) {''')
    replace(path, '''        bool wrap_key = old_key && *old_key == 0x01;
        pin_derive_session(CONST_BYTE_ARRAY(dhash, 16), new_session);
        ret = PICOKEYS_OK;
        if (wrap_key) {
            if (file_get_size(ef_keydev) != 33) { ret = PICOKEYS_EXEC_ERROR; }
            else { ret = encrypt_with_aad(new_session, CONST_BYTE_ARRAY(old_key + 1, 32), 2, wrapped + 1); }
        }
        if (ret == PICOKEYS_OK) {
            ret = file_put_data(ef_pin, CONST_BYTE_ARRAY(hsh, sizeof(hsh)));
            if (ret == PICOKEYS_OK) { flash_commit(); }
        }
        if (ret == PICOKEYS_OK && wrap_key) {
            ret = file_put_data(ef_keydev, CONST_BYTE_ARRAY(wrapped, sizeof(wrapped)));
            if (ret == PICOKEYS_OK) { flash_commit(); keydev_unlocked = true; }
        }
        if (ret == PICOKEYS_OK) { memcpy(session_pin, new_session, sizeof(new_session)); }''', '''        pin_derive_session(CONST_BYTE_ARRAY(dhash, 16), new_session);
        ret = PICOKEYS_EXEC_ERROR;
        if (old_key && *old_key == 0x01 && file_get_size(ef_keydev) == 33) {
            ret = encrypt_with_aad(new_session, CONST_BYTE_ARRAY(old_key + 1, 32), 2, wrapped + 1);
        }
        if (ret == PICOKEYS_OK) { ret = keycore_commit_pin_pair(hsh, wrapped); }
        if (ret == PICOKEYS_OK) { memcpy(session_pin, new_session, sizeof(new_session)); keydev_unlocked = true; keycore_refresh_pin_token_views(); }''')
    replace(path, '''        uint8_t new_session[32];
        pin_derive_session(CONST_BYTE_ARRAY(dhash, 16), new_session);
        ret = keycore_store_pin_wrapped_key(keydev, new_session);
        if (ret == PICOKEYS_OK) { memcpy(session_pin, new_session, sizeof(new_session)); }
        mbedtls_platform_zeroize(new_session, sizeof(new_session));
        if (ret != PICOKEYS_OK) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }
        if (file_put_data(ef_pin, CONST_BYTE_ARRAY(pin_data, sizeof(pin_data))) != PICOKEYS_OK) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }''', '''        uint8_t new_session[32], wrapped[61];
        pin_derive_session(CONST_BYTE_ARRAY(dhash, 16), new_session);
        ret = keycore_prepare_pin_wrapped_key(keydev, new_session, wrapped);
        if (ret == PICOKEYS_OK) { ret = keycore_commit_pin_pair(pin_data, wrapped); }
        if (ret == PICOKEYS_OK) { memcpy(session_pin, new_session, sizeof(new_session)); keydev_unlocked = true; keycore_refresh_pin_token_views(); }
        mbedtls_platform_zeroize(new_session, sizeof(new_session));
        mbedtls_platform_zeroize(wrapped, sizeof(wrapped));
        if (ret != PICOKEYS_OK) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }''')
