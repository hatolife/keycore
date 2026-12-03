"""隔離評価用の認証情報保護と救済鍵処理を失敗時拒否にする。"""


def stage_credential_entropy(fido, sdk, replace, include_api):
    path = fido / 'credential.c'
    replace(path, '        credential_derive_chacha_key(key, cred_id);', '''        ret = credential_derive_chacha_key(key, cred_id);
        if (ret != 0) { mbedtls_platform_zeroize(key, sizeof(key)); return ret; }''')
    replace(path, '''        mbedtls_chachapoly_setkey(&chatx, key);
        ret = mbedtls_chachapoly_auth_decrypt(&chatx, cred_id_len - hdr_len,''', '''        ret = mbedtls_chachapoly_setkey(&chatx, key);
        mbedtls_platform_zeroize(key, sizeof(key));
        if (ret == 0) ret = mbedtls_chachapoly_auth_decrypt(&chatx, cred_id_len - hdr_len,''')
    replace(path, '        ret = memcmp(outk, cred_id + cred_id_len - CRED_SILENT_TAG_LEN, CRED_SILENT_TAG_LEN);', '''        if (ret == 0) ret = mbedtls_ct_memcmp(outk, cred_id + cred_id_len - CRED_SILENT_TAG_LEN, CRED_SILENT_TAG_LEN);
        mbedtls_platform_zeroize(outk, sizeof(outk));''')
    replace(path, '    credential_derive_chacha_key(key, (const uint8_t *)CRED_PROTO);', '''    int ret = credential_derive_chacha_key(key, (const uint8_t *)CRED_PROTO);
    if (ret != 0) { mbedtls_platform_zeroize(key, sizeof(key)); *cred_id_len = 0; CBOR_ERROR(CTAP2_ERR_PROCESSING); }''')
    replace(path, '''    mbedtls_chachapoly_setkey(&chatx, key);
    int ret = mbedtls_chachapoly_encrypt_and_tag(&chatx, rs,''', '''    ret = mbedtls_chachapoly_setkey(&chatx, key);
    mbedtls_platform_zeroize(key, sizeof(key));
    if (ret == 0) ret = mbedtls_chachapoly_encrypt_and_tag(&chatx, rs,''')
    replace(path, '''    credential_silent_tag(cred_id, *cred_id_len, rp_id_hash, cred_id + CRED_PROTO_LEN + CRED_IV_LEN + rs + CRED_TAG_LEN);''', '''    if (credential_silent_tag(cred_id, *cred_id_len, rp_id_hash, cred_id + CRED_PROTO_LEN + CRED_IV_LEN + rs + CRED_TAG_LEN) != 0) {
        *cred_id_len = 0;
        CBOR_ERROR(CTAP2_ERR_PROCESSING);
    }''')
    # 鍵導出の失敗を成功として扱わず、途中の秘密値も消去する。
    text = path.read_text()
    for name, size in [('credential_derive_hmac_key', 64), ('credential_derive_chacha_key', 32), ('credential_derive_large_blob_key', 32)]:
        start = text.index('int ' + name + '(', text.index('int credential_derive_hmac_key('))
        end = text.index('\n}\n', start) + 3
        old = text[start:end]
        new = old.replace('        return r;', f'        mbedtls_platform_zeroize(outk, {size});\n        return r;')
        new = new.replace('    mbedtls_md_hmac(', '    if (r == 0) r = mbedtls_md_hmac(')
        new = new.replace('    return 0;', f'    if (r != 0) mbedtls_platform_zeroize(outk, {size});\n    return r;')
        replace(path, old, new)
    # 変更世代は認証情報の実変更より前に同期して確定する。
    replace(fido / 'fido.c', '    flash_commit();\n    return PICOKEYS_OK;\n}\n\n#define CTAP_CBOR', '    return flash_commit_sync(5000) ? PICOKEYS_OK : PICOKEYS_ERR_MEMORY_FATAL;\n}\n\n#define CTAP_CBOR')
    path = sdk / 'rescue.c'
    include_api(path)
    replace(path, '    uint8_t record[DEVCERT_KEY_GCM_SIZE] = { 0 };', '    if (keycore_rng_reseed() != 0) return PICOKEYS_EXEC_ERROR;\n    uint8_t record[DEVCERT_KEY_GCM_SIZE] = { 0 };')
    replace(path, '        // Generate new key\n', '        // Generate new key\n        if (keycore_rng_reseed() != 0) return SW_EXEC_ERROR();\n')
    replace(path, '    uint8_t p1 = P1(apdu);\n    if (p1 == 0x01)', '    uint8_t p1 = P1(apdu);\n    if ((p1 == 0x01 || p1 == 0x02) && keycore_rng_available() != 0) { res_APDU_size = 0; return SW_EXEC_ERROR(); }\n    if (p1 == 0x01)')
    replace(path, '    return SW_OK();\n}\n\nstatic void led_3_blinks', '    if ((p1 == 0x01 || p1 == 0x02) && keycore_rng_available() != 0) { res_APDU_size = 0; return SW_EXEC_ERROR(); }\n    return SW_OK();\n}\n\nstatic void led_3_blinks')
