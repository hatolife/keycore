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
