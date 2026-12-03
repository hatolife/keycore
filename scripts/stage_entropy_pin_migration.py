"""PIN照合後の旧形式移行を組保存に接続する。"""


def stage_pin_migration(fido, replace):
    path = fido / 'fido.c'
    # 読込み時の暗黙の形式2→3書込みを除去し、PIN照合後の組保存だけに限定する。
    replace(path, '''                    if (format == 0x02) {
                        tmp_key[0] = 0x03;
                        ret = encrypt_with_aad(session_pin, CONST_BYTE_ARRAY(key, 32), 2, tmp_key + 1);
                        if (ret != PICOKEYS_OK) {
                            mbedtls_platform_zeroize(tmp_key, sizeof(tmp_key));
                            return PICOKEYS_EXEC_ERROR;
                        }
                        file_put_data(ef_keydev, CONST_BYTE_ARRAY(tmp_key, sizeof(tmp_key)));
                        flash_commit();
                    }
''', '')
    replace(path, '            if (format == 0x01 || format == 0x02 || format == 0x03) { // Format indicator', '''            if ((fid_size == 33 && format != 0x01) || (fid_size == 61 && format != 0x02 && format != 0x03)) { return PICOKEYS_EXEC_ERROR; }
            if (format == 0x01 || format == 0x02 || format == 0x03) { // Format indicator''')
    replace(path, '''        }
    }

    if (pin_wrapped) {''', '''        } else { return PICOKEYS_EXEC_ERROR; }
    }

    if (pin_wrapped) {''')
    path = fido / 'cbor_client_pin.c'
    # 既存ヘルパーは不要になり、旧形式を直接Flashへ書く経路を残さない。
    source = path.read_text()
    start = source.index('static int check_keydev_encrypted(')
    end = source.index('static bool pin_policy_pass(', start)
    replace(path, source[start:end], '')
    replace(path, 'static int initialize(void) {', '#include "pin_migration.inc"\n\nstatic int initialize(void) {')
    for anchor in ('        new_pin_mismatches = 0;\n        uint16_t new_pin_plain_len', '        file_t *ef_minpin = file_search_by_fid(EF_MINPINLEN, NULL, SPECIFY_EF);'):
        source = path.read_text()
        start = source.index('        if (off == 2) {\n            // Upgrade pin file to new format')
        end = source.index(anchor, start)
        replace(path, source[start:end], '''        if (keycore_finish_verified_pin(pin_data, off == 2, paddedNewPin) != PICOKEYS_OK) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }
        new_pin_mismatches = 0;
''')
    # 変更側の既存リセットと重複しないようにする。
    replace(path, '        new_pin_mismatches = 0;\n        new_pin_mismatches = 0;','        new_pin_mismatches = 0;')
    # 旧式の外部鍵機能は32バイト鍵を前提とする。新形式を渡してバッファを越えないようにする。
    path = fido / 'cbor_config.c'
    replace(path, '''        else if (vendorCommandId == CTAP_CONFIG_AUT_ENABLE) {
            if (!file_has_data(ef_keydev)) {''', '''        else if (vendorCommandId == CTAP_CONFIG_AUT_ENABLE) {
            if (file_get_size(ef_keydev) != 32 || !file_has_data(ef_keydev)) {''')
    path = fido / 'cbor_vendor.c'
    replace(path, '            uint8_t zeros[32];', '''            if (vendorParam.len != 12 + 32 + 16 || (file_has_data(ef_keydev) && file_get_size(ef_keydev) != 32)) { CBOR_ERROR(CTAP2_ERR_NOT_ALLOWED); }
            uint8_t zeros[32];''')
    replace(path, '        size_t keyenc_len = file_get_size(ef_keydev_enc);', '''        size_t keyenc_len = file_get_size(ef_keydev_enc);
        has_keydev_dec = false;
        mbedtls_platform_zeroize(keydev_dec, sizeof(keydev_dec));
        if (!keyenc || keyenc_len != 12 + sizeof(keydev_dec) + 16) { CBOR_ERROR(CTAP2_ERR_INTEGRITY_FAILURE); }''')
    replace(path, '''        if (ret != 0) {
            CBOR_ERROR(CTAP1_ERR_INVALID_PARAMETER);
        }
        has_keydev_dec = true;''', '''        if (ret != 0) {
            mbedtls_platform_zeroize(keydev_dec, sizeof(keydev_dec));
            CBOR_ERROR(CTAP1_ERR_INVALID_PARAMETER);
        }
        has_keydev_dec = true;''')
