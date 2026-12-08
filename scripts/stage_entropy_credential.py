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
    # 救済署名の一部だけが書き出された場合も成功応答にしない。
    replace(path, "        mbedtls_mpi_write_binary(&r, res_APDU, key_size / 2); res_APDU_size = key_size / 2;\n        mbedtls_mpi_write_binary(&s, res_APDU + res_APDU_size, key_size / 2); res_APDU_size += key_size / 2;", """        ret = mbedtls_mpi_write_binary(&r, res_APDU, key_size / 2);
        if (ret == 0) ret = mbedtls_mpi_write_binary(&s, res_APDU + key_size / 2, key_size / 2);
        if (ret != 0) {
            mbedtls_platform_zeroize(res_APDU, key_size);
            res_APDU_size = 0;
        }
        else { res_APDU_size = key_size; }""")
    replace(path, "        mbedtls_mpi_free(&s);\n    }\n    else if (p1 == 0x02)", "        mbedtls_mpi_free(&s);\n        if (ret != 0) return SW_EXEC_ERROR();\n    }\n    else if (p1 == 0x02)")
    # 救済署名・公開鍵計算の前にも主要源を再確認し、障害中の応答を拒否する。
    replace(path, '        if (!rescue_require_user_presence()) {\n            return SW_CONDITIONS_NOT_SATISFIED();\n        }\n        mbedtls_ecp_keypair ecp;', '        if (!rescue_require_user_presence()) {\n            return SW_CONDITIONS_NOT_SATISFIED();\n        }\n        if (keycore_rng_reseed() != 0) return SW_EXEC_ERROR();\n        mbedtls_ecp_keypair ecp;')
    replace(path, '        // Return public key\n        if (apdu.nc != 0) {\n            return SW_WRONG_LENGTH();\n        }', '        // Return public key\n        if (apdu.nc != 0) {\n            return SW_WRONG_LENGTH();\n        }\n        if (keycore_rng_reseed() != 0) return SW_EXEC_ERROR();')
    replace(path, '    if ((p1 == 0x01 || p1 == 0x02) && keycore_rng_available() != 0) { res_APDU_size = 0; return SW_EXEC_ERROR(); }\n    return SW_OK();', '    if ((p1 == 0x01 || p1 == 0x02) && keycore_rng_available() != 0) { mbedtls_platform_zeroize(res_APDU, res_APDU_size); res_APDU_size = 0; return SW_EXEC_ERROR(); }\n    return SW_OK();')
    # 外部鍵の鍵交換では必須再シードを行い、応答完成までセッションを有効化しない。
    path = fido / 'cbor_vendor.c'
    include_api(path)
    signature = 'static int cbor_vendor_generic(uint8_t cmd, const uint8_t *data, size_t len) {'
    replace(path, signature, """static CborError mse_agree(const CborByteString *kax, const CborByteString *kay, CborEncoder *encoder, CborEncoder *mapEncoder, CborEncoder *mapEncoder2) {
    mse_clear();
    if (keycore_rng_reseed() != 0) return CTAP2_ERR_PROCESSING;
    mbedtls_ecdh_context hkey;
    mbedtls_ecdh_init(&hkey);
    uint8_t buf[MBEDTLS_ECP_MAX_BYTES] = {0};
    size_t olen = 0;
    int ret = mbedtls_ecdh_setup(&hkey, MBEDTLS_ECP_DP_SECP256R1);
    if (ret == 0) ret = mbedtls_ecdh_gen_public(&hkey.ctx.mbed_ecdh.grp, &hkey.ctx.mbed_ecdh.d, &hkey.ctx.mbed_ecdh.Q, random_fill_iterator, NULL);
    if (ret == 0) ret = mbedtls_mpi_lset(&hkey.ctx.mbed_ecdh.Qp.Z, 1);
    if (ret == 0) ret = mbedtls_mpi_read_binary(&hkey.ctx.mbed_ecdh.Qp.X, kax->data, kax->len);
    if (ret == 0) ret = mbedtls_mpi_read_binary(&hkey.ctx.mbed_ecdh.Qp.Y, kay->data, kay->len);
    if (ret == 0) ret = mbedtls_ecp_point_write_binary(&hkey.ctx.mbed_ecdh.grp, &hkey.ctx.mbed_ecdh.Qp, MBEDTLS_ECP_PF_UNCOMPRESSED, &olen, mse.Qpt, sizeof(mse.Qpt));
    if (ret == 0 && olen != sizeof(mse.Qpt)) ret = -1;
    if (ret == 0) ret = mbedtls_ecdh_calc_secret(&hkey, &olen, buf, sizeof(buf), random_fill_iterator, NULL);
    if (ret == 0 && olen != 32) ret = -1;
    if (ret == 0) ret = mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), NULL, 0, buf, olen, mse.Qpt, sizeof(mse.Qpt), mse.key_enc, sizeof(mse.key_enc));
    mbedtls_platform_zeroize(buf, sizeof(buf));
    CborError error = ret == 0 ? CborNoError : CTAP1_ERR_INVALID_PARAMETER;
    if (error == CborNoError) error = cbor_encoder_create_map(encoder, mapEncoder, 1);
    if (error == CborNoError) error = cbor_encode_uint(mapEncoder, 0x01);
    if (error == CborNoError) error = COSE_key_shared(&hkey, mapEncoder, mapEncoder2);
    if (error == CborNoError) error = cbor_encoder_close_container(encoder, mapEncoder);
    mbedtls_ecdh_free(&hkey);
    if (keycore_rng_available() != 0) error = CTAP2_ERR_PROCESSING;
    if (error != CborNoError) mse_clear();
    else mse.init = true;
    return error;
}

""" + signature)
    text = path.read_text()
    start = text.index('            mbedtls_ecdh_context hkey;', text.index('else if (cmd == CTAP_VENDOR_MSE)'))
    end = text.index('            mbedtls_ecdh_free(&hkey);\n        }\n    }\n    else if (cmd == CTAP_VENDOR_UNLOCK)', start) + len('            mbedtls_ecdh_free(&hkey);')
    replace(path, text[start:end], """            CBOR_CHECK(mse_agree(&kax, &kay, &encoder, &mapEncoder, &mapEncoder2));
            resp_size = cbor_encoder_get_buffer_size(&encoder, ctap_resp->init.data + 1);
            vault_response_handled = true;""")
    # 外部鍵の一回限りのセッションを異常時にも消費し、復号失敗時の出力を消す。
    replace(path, '    if (data == NULL || len < 16) {\n        mse_clear();', '    if (!mse.init || data == NULL || len < 16 || keycore_rng_available() != 0) {\n        if (data != NULL) mbedtls_platform_zeroize(data, len);\n        mse_clear();')
    replace(path, '    mbedtls_chachapoly_setkey(&chatx, mse.key_enc + 12);\n    int ret = mbedtls_chachapoly_auth_decrypt', '    int ret = mbedtls_chachapoly_setkey(&chatx, mse.key_enc + 12);\n    if (ret == 0) ret = mbedtls_chachapoly_auth_decrypt')
    replace(path, '    mbedtls_chachapoly_free(&chatx);\n    mse_clear();\n    return ret;', '    mbedtls_chachapoly_free(&chatx);\n    mse_clear();\n    if (ret != 0) mbedtls_platform_zeroize(data, len);\n    return ret;')
    replace(path, '    else if (cmd == CTAP_VENDOR_UNLOCK) {\n        if (mse.init == false)', '    else if (cmd == CTAP_VENDOR_UNLOCK) {\n        has_keydev_dec = false;\n        mbedtls_platform_zeroize(keydev_dec, sizeof(keydev_dec));\n        if (mse.init == false)')
    replace(path, '        if (vendorParam.present == false || vendorParam.len != sizeof(keydev_dec) + 16) {\n            CBOR_ERROR', '        if (vendorParam.present == false || vendorParam.len != sizeof(keydev_dec) + 16) {\n            mse_clear();\n            CBOR_ERROR')
    replace(path, '        mbedtls_chachapoly_setkey(&chatx, vendorParam.data);\n        ret = mbedtls_chachapoly_auth_decrypt', '        ret = mbedtls_chachapoly_setkey(&chatx, vendorParam.data);\n        if (ret == 0) ret = mbedtls_chachapoly_auth_decrypt')
    replace(path, '    CBOR_FREE_BYTE_STRING(vendorParam);\n', '    if (vendorParam.data != NULL) mbedtls_platform_zeroize(vendorParam.data, vendorParam.len);\n    CBOR_FREE_BYTE_STRING(vendorParam);\n')
    # 外部認証用CSRの署名前に主要源を確認し、確保した暗号コンテキストを必ず解放する。
    text = path.read_text()
    start = text.index('            uint8_t buffer[1024];', text.index('else if (cmd == CTAP_VENDOR_EA)'))
    end = text.index('            CBOR_CHECK(cbor_encoder_create_map(&encoder, &mapEncoder, 1));', start)
    replace(path, text[start:end], '''            uint8_t buffer[1024];
            if (keycore_rng_reseed() != 0) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }
            uint8_t keydev[32] = {0};
            int ret = load_keydev(keydev);
            if (ret != 0) {
                mbedtls_platform_zeroize(keydev, sizeof(keydev));
                CBOR_ERROR(CTAP1_ERR_OTHER);
            }
            mbedtls_pk_context key;
            mbedtls_pk_init(&key);
            ret = mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
            if (ret == 0) ret = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key), keydev, sizeof(keydev));
            mbedtls_platform_zeroize(keydev, sizeof(keydev));
            if (ret == 0) ret = mbedtls_ecp_keypair_calc_public(mbedtls_pk_ec(key), random_fill_iterator, NULL);
            mbedtls_x509write_csr ctx;
            mbedtls_x509write_csr_init(&ctx);
            if (ret == 0) {
                int n = snprintf((char *) buffer, sizeof(buffer), "C=ES,O=Pico Keys,OU=Authenticator Attestation,CN=Pico Fido EE Serial %s", pico_serial_str);
                if (n < 0 || (size_t)n >= sizeof(buffer)) ret = -1;
            }
            if (ret == 0) ret = mbedtls_x509write_csr_set_subject_name(&ctx, (char *) buffer);
            mbedtls_x509write_csr_set_key(&ctx, &key);
            mbedtls_x509write_csr_set_md_alg(&ctx, MBEDTLS_MD_SHA256);
            if (ret == 0) ret = mbedtls_x509write_csr_set_extension(&ctx, "\\x2B\\x06\\x01\\x04\\x01\\x82\\xE5\\x1C\\x01\\x01\\x04", 0xB, 0, aaguid, sizeof(aaguid));
            if (ret == 0) ret = mbedtls_x509write_csr_der(&ctx, buffer, sizeof(buffer), random_fill_iterator, NULL);
            mbedtls_x509write_csr_free(&ctx);
            mbedtls_pk_free(&key);
            if (ret <= 0 || keycore_rng_available() != 0) {
                mbedtls_platform_zeroize(buffer, sizeof(buffer));
                CBOR_ERROR(CTAP2_ERR_PROCESSING);
            }
''')
    # 新形式のPIN保護を旧式外部鍵へ降格させず、拒否時もMSE状態を消費する。
    replace(path, 'int mse_decrypt_ct(uint8_t *data, size_t len) {', 'void mse_cancel(void) { mse_clear(); }\n\nint mse_decrypt_ct(uint8_t *data, size_t len) {')
    replace(fido / 'ctap.h', 'extern int mse_decrypt_ct(uint8_t *, size_t);', 'extern void mse_cancel(void);\nextern int mse_decrypt_ct(uint8_t *, size_t);')
    path = fido / 'cbor_config.c'
    include_api(path)
    replace(path, '            if (file_get_size(ef_keydev) != 32 || !file_has_data(ef_keydev)) {\n                CBOR_ERROR', '            if (file_get_size(ef_keydev) != 32 || !file_has_data(ef_keydev)) {\n                mse_cancel();\n                CBOR_ERROR')
    replace(path, '            if (vendorParamByteString.present == false || vendorParamByteString.len != 32 + 16) {\n                CBOR_ERROR', '            if (vendorParamByteString.present == false || vendorParamByteString.len != 32 + 16) {\n                mse_cancel();\n                CBOR_ERROR')
    replace(path, '            if (random_fill_buffer(BYTE_ARRAY(key_dev_enc, 12)) != 0) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }', '            if (keycore_rng_reseed() != 0 || random_fill_buffer(BYTE_ARRAY(key_dev_enc, 12)) != 0) { mbedtls_platform_zeroize(key_dev_enc, sizeof(key_dev_enc)); CBOR_ERROR(CTAP2_ERR_PROCESSING); }')
    replace(path, '            mbedtls_chachapoly_setkey(&chatx, vendorParamByteString.data);\n            ret = mbedtls_chachapoly_encrypt_and_tag', '            ret = mbedtls_chachapoly_setkey(&chatx, vendorParamByteString.data);\n            if (ret == 0) ret = mbedtls_chachapoly_encrypt_and_tag')
    replace(path, '            mbedtls_chachapoly_free(&chatx);\n            if (ret != 0) {\n                CBOR_ERROR', '            mbedtls_chachapoly_free(&chatx);\n            if (ret != 0) {\n                mbedtls_platform_zeroize(key_dev_enc, sizeof(key_dev_enc));\n                CBOR_ERROR')
    replace(path, '    CBOR_FREE_BYTE_STRING(vendorParamByteString);', '    if (vendorParamByteString.data != NULL) mbedtls_platform_zeroize(vendorParamByteString.data, vendorParamByteString.len);\n    CBOR_FREE_BYTE_STRING(vendorParamByteString);')
