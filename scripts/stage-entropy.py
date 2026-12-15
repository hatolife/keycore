#!/usr/bin/env python3
"""固定上流の作業コピーにだけ隔離乱数評価パッチを適用する。"""
import argparse
from pathlib import Path
from stage_entropy_reset import stage_reset_entropy
from stage_entropy_pin_pair import stage_pin_pair
from stage_entropy_pin_migration import stage_pin_migration
from stage_entropy_pin_reject import stage_pin_reject
from stage_entropy_credential import stage_credential_entropy


def replace(path, old, new, count=1):
    text = path.read_text()
    if text.count(old) != count:
        raise RuntimeError(f'Unexpected upstream content: {path}: {old!r}')
    path.write_text(text.replace(old, new))


def include_api(path):
    replace(path, '#include "picokeys.h"', '#include "picokeys.h"\n#include "rng_service.h"')


def stage_entropy(stage):
    fido = stage / 'src/fido'
    sdk = stage / 'pico-keys-sdk/src'
    # 上流はCTR_DRBGをホスト専用にしている。隔離評価用の作業コピーでのみ有効化する。
    replace(stage / 'pico-keys-sdk/config/mbedtls_config.h',
            '#ifdef ENABLE_EMULATION\n#define MBEDTLS_CTR_DRBG_C\n#endif',
            '#define MBEDTLS_CTR_DRBG_C')
    random = sdk / 'rng/random.c'
    include_api(random)
    replace(random, '#include "random.h"', '#include "random.h"\n#include <mbedtls/platform_util.h>')
    text = random.read_text()
    # 上流の非暗号用プールを参照する経路を除去し、同一APIを共通DRBGに接続する。
    start = text.index('#define RANDOM_BYTES_LENGTH 32')
    random.write_text(text[:start] + '''#define RANDOM_BYTES_LENGTH 32
void random_init(void) {
    (void)keycore_rng_initialize();
}

/* この隔離構成では呼出し元所有のバッファだけを許可する。 */
const uint8_t *random_bytes_get(size_t len) {
    (void)len;
    return NULL;
}

int random_fill_iterator(void *arg, unsigned char *out, size_t out_len) {
    random_fill_iterator_ctx_t *ctx = (random_fill_iterator_ctx_t *)arg;
    if (!out_len) { return 0; }
    if (!out || out_len > 1024) { return -1; }
    if ((ctx && ctx->cancel) || keycore_rng_fill(out, out_len) != 0 || (ctx && ctx->cancel)) {
        mbedtls_platform_zeroize(out, out_len);
        return -1;
    }
    if (ctx) { ctx->index = (uint8_t)((ctx->index + out_len) % RANDOM_BYTES_LENGTH); }
    return 0;
}

int random_fill_buffer(byte_array_t buffer) {
    return random_fill_iterator(NULL, buffer.data, buffer.len);
}
''')
    replace(sdk / 'main.c', '        hwrng_task();\n', '')
    # RNG失敗を握り潰すLinux試験用OTPコールバックも修正する。
    replace(sdk / 'otp/otp_linux.c', '    random_fill_buffer(BYTE_ARRAY(output, output_len));\n    return 0;', '    return random_fill_buffer(BYTE_ARRAY(output, output_len));')
    replace(sdk / 'crypto_utils.c', '    random_fill_buffer(BYTE_ARRAY(nonce, 12));', '    if (random_fill_buffer(BYTE_ARRAY(nonce, 12)) != 0) { return PICOKEYS_EXEC_ERROR; }')
    replace(sdk / 'eac.c', '    memcpy(sm_nonce, random_bytes_get(8), 8);', '    sm_active = false;\n    if (random_fill_buffer(BYTE_ARRAY(sm_nonce, sizeof(sm_nonce))) != 0) { return; }')
    # 失敗時に未初期化の認証器をコマンドから使用しない。
    path = fido / 'fido.c'
    include_api(path)
    replace(fido / 'fido.h', 'extern void init_fido(void);', 'extern int init_fido(void);\nextern bool keycore_fido_available(void);')
    replace(fido / 'fido.h', 'extern void scan_all(void);', 'extern int scan_all(void);')
    replace(path, '''        if (force) {
            init_fido();
        }
        a->process_apdu = fido_process_apdu;
        a->unload = fido_unload;''', '''        a->process_apdu = fido_process_apdu;
        a->unload = fido_unload;
        if (force && init_fido() != PICOKEYS_OK) { return PICOKEYS_EXEC_ERROR; }
        if (!keycore_fido_available()) { return PICOKEYS_EXEC_ERROR; }''')
    # 証明書生成の設定失敗も伝播し、PKが所有する鍵コピーを必ず解放する。
    text = path.read_text()
    start = text.index('static int x509_create_cert(')
    end = text.index('\n}\n', start) + 2
    replace(path, text[start:end], '''static int x509_create_cert(mbedtls_ecdsa_context *ecdsa, uint8_t *buffer, size_t buffer_size) {
    if (keycore_rng_reseed() != 0) { mbedtls_platform_zeroize(buffer, buffer_size); return PICOKEYS_EXEC_ERROR; }
    mbedtls_x509write_cert ctx;
    mbedtls_pk_context key;
    uint8_t serial[16] = {0};
    mbedtls_x509write_crt_init(&ctx);
    mbedtls_pk_init(&key);
    mbedtls_x509write_crt_set_version(&ctx, MBEDTLS_X509_CRT_VERSION_3);
    int ret = mbedtls_pk_setup(&key, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    if (ret == 0) ret = mbedtls_ecdsa_from_keypair(mbedtls_pk_ec(key), ecdsa);
    if (ret == 0) ret = mbedtls_x509write_crt_set_validity(&ctx, "20220901000000", "20720831235959");
    if (ret == 0) ret = mbedtls_x509write_crt_set_issuer_name(&ctx, "C=ES,O=Pico HSM,CN=Pico FIDO");
    if (ret == 0) ret = mbedtls_x509write_crt_set_subject_name(&ctx, "C=ES,O=Pico HSM,CN=Pico FIDO");
    if (ret == 0) ret = random_fill_buffer(BYTE_ARRAY(serial, sizeof(serial)));
    if (ret == 0) ret = mbedtls_x509write_crt_set_serial_raw(&ctx, serial, sizeof(serial));
    mbedtls_platform_zeroize(serial, sizeof(serial));
    if (ret == 0) {
        mbedtls_x509write_crt_set_subject_key(&ctx, &key);
        mbedtls_x509write_crt_set_issuer_key(&ctx, &key);
        mbedtls_x509write_crt_set_md_alg(&ctx, MBEDTLS_MD_SHA256);
        ret = mbedtls_x509write_crt_set_basic_constraints(&ctx, 0, 0);
    }
    if (ret == 0) ret = mbedtls_x509write_crt_set_subject_key_identifier(&ctx);
    if (ret == 0) ret = mbedtls_x509write_crt_set_authority_key_identifier(&ctx);
    if (ret == 0) ret = mbedtls_x509write_crt_set_key_usage(&ctx, MBEDTLS_X509_KU_DIGITAL_SIGNATURE | MBEDTLS_X509_KU_KEY_CERT_SIGN);
    if (ret == 0) ret = mbedtls_x509write_crt_der(&ctx, buffer, buffer_size, random_fill_iterator, NULL);
    mbedtls_x509write_crt_free(&ctx);
    mbedtls_pk_free(&key);
    if (ret <= 0 || (size_t)ret > buffer_size || keycore_rng_available() != 0) { mbedtls_platform_zeroize(buffer, buffer_size); return PICOKEYS_EXEC_ERROR; }
    return ret;
}''')
    # 鍵のスコープ消去属性を付ける0033の製品パッチと両立する。
    outk_decl = next(line for line in path.read_text().splitlines() if line.startswith('    uint8_t outk[67]') and line.endswith('//SECP521R1 key is 66 bytes length'))
    replace(path, outk_decl, '    if (new_key && keycore_rng_reseed() != 0) { return PICOKEYS_EXEC_ERROR; }\n' + outk_decl)
    replace(path, '            random_fill_buffer(BYTE_ARRAY((uint8_t *)&val, sizeof(val)));', '            if (random_fill_buffer(BYTE_ARRAY((uint8_t *)&val, sizeof(val))) != 0) { mbedtls_platform_zeroize(outk, sizeof(outk)); return PICOKEYS_EXEC_ERROR; }')
    replace(path, '            int ret = mbedtls_ecdsa_genkey(&ecdsa,', '            if (keycore_rng_reseed() != 0) { mbedtls_ecdsa_free(&ecdsa); return PICOKEYS_EXEC_ERROR; }\n            int ret = mbedtls_ecdsa_genkey(&ecdsa,')
    replace(path, '            encrypt_keydev_f1(keydev);', '            ret = encrypt_keydev_f1(keydev);')
    replace(path, '            random_fill_buffer(BYTE_ARRAY(t, sizeof(t)));', '            if (random_fill_buffer(BYTE_ARRAY(t, sizeof(t))) != 0) { return PICOKEYS_EXEC_ERROR; }', 2)
    for token in ('ef_authtoken', 'ef_pauthtoken'):
        old = f'            file_put_data({token}, CONST_BYTE_ARRAY(t, sizeof(t)));'
        replace(path, old, f'            int ret = file_put_data({token}, CONST_BYTE_ARRAY(t, sizeof(t)));\n            mbedtls_platform_zeroize(t, sizeof(t));\n            if (ret != PICOKEYS_OK) {{ return ret; }}')
    replace(path, '        file_put_data(ef_dev_state, CONST_BYTE_ARRAY(random_bytes_get(32), 32));', '''        uint8_t generated[32];
        if (random_fill_buffer(BYTE_ARRAY(generated, sizeof(generated))) != 0) { return PICOKEYS_EXEC_ERROR; }
        int ret = file_put_data(ef_dev_state, CONST_BYTE_ARRAY(generated, sizeof(generated)));
        mbedtls_platform_zeroize(generated, sizeof(generated));
        if (ret != PICOKEYS_OK) { return ret; }''', 2)
    for target in ('dev_state', 'dev_state + 16'):
        replace(path, f'            random_fill_buffer(BYTE_ARRAY({target}, 16));', f'            if (random_fill_buffer(BYTE_ARRAY({target}, 16)) != 0) {{ mbedtls_platform_zeroize(dev_state, sizeof(dev_state)); return PICOKEYS_EXEC_ERROR; }}')
    replace(path, '        file_put_data(ef_dev_state, CONST_BYTE_ARRAY(dev_state, 32));', '        int ret = file_put_data(ef_dev_state, CONST_BYTE_ARRAY(dev_state, 32));\n        mbedtls_platform_zeroize(dev_state, sizeof(dev_state));\n        if (ret != PICOKEYS_OK) { return ret; }')
    replace(path, '''void scan_all(void) {
    file_scan_flash();
    scan_files_fido();
}

extern bool needs_power_cycle;
void init_fido(void) {
    fido_object_authorization_session_invalidate();
    keydev_unlocked = false;
    scan_all();''', '''int scan_all(void) {
    if (keycore_rng_available() != 0) { return PICOKEYS_EXEC_ERROR; }
    file_scan_flash();
    return scan_files_fido();
}

static bool fido_init_ok = false;
bool keycore_fido_available(void) {
    return fido_init_ok && keycore_rng_available() == 0;
}
extern bool needs_power_cycle;
int init_fido(void) {
    fido_init_ok = false;
    fido_object_authorization_session_invalidate();
    keydev_unlocked = false;
    int ret = scan_all();
    if (ret != PICOKEYS_OK) { return ret; }''')
    replace(path, '    needs_power_cycle = false;\n}', '    needs_power_cycle = false;\n    fido_init_ok = true;\n    return PICOKEYS_OK;\n}')
    replace(path, 'int fido_process_apdu(void) {', 'int fido_process_apdu(void) {\n    if (!keycore_fido_available()) { return SW_EXEC_ERROR(); }')
    replace(path, '                int r = cmd->cmd_handler();\n                return r;', '                int r = cmd->cmd_handler();\n                if (!keycore_fido_available()) { res_APDU_size = 0; return SW_EXEC_ERROR(); }\n                return r;')
    # 初期化中の必須レコード欠落・保存エラーを成功としない。
    replace(path, "        printf(\"FATAL ERROR: KEY DEV not found in memory!\\r\\n\");", "        printf(\"FATAL ERROR: KEY DEV not found in memory!\\r\\n\");\n        return PICOKEYS_EXEC_ERROR;")
    replace(path, "        printf(\"FATAL ERROR: CERT DEV not found in memory!\\r\\n\");", "        printf(\"FATAL ERROR: CERT DEV not found in memory!\\r\\n\");\n        return PICOKEYS_EXEC_ERROR;")
    replace(path, "        printf(\"FATAL ERROR: Global counter not found in memory!\\r\\n\");", "        printf(\"FATAL ERROR: Global counter not found in memory!\\r\\n\");\n        return PICOKEYS_EXEC_ERROR;")
    replace(path, "        printf(\"FATAL ERROR: Auth Token not found in memory!\\r\\n\");", "        printf(\"FATAL ERROR: Auth Token not found in memory!\\r\\n\");\n        return PICOKEYS_EXEC_ERROR;")
    replace(path, "        printf(\"FATAL ERROR: Persistent Auth Token not found in memory!\\r\\n\");", "        printf(\"FATAL ERROR: Persistent Auth Token not found in memory!\\r\\n\");\n        return PICOKEYS_EXEC_ERROR;")
    replace(path, "            if ((ret = load_keydev(outk)) != 0) {\n                return ret;\n            }", "            if ((ret = load_keydev(outk)) != 0) {\n                mbedtls_platform_zeroize(outk, sizeof(outk));\n                return ret;\n            }")
    replace(path, "            ret = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1, &key, outk, sizeof(outk));", "            ret = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1, &key, outk, sizeof(outk));\n            mbedtls_platform_zeroize(outk, sizeof(outk));")
    replace(path, "            if (ret <= 0) {\n                return ret;\n            }\n            file_put_data(ef_certdev, CONST_BYTE_ARRAY(cert + sizeof(cert) - ret, ret));", "            if (ret <= 0) { return ret < 0 ? ret : PICOKEYS_EXEC_ERROR; }\n            ret = file_put_data(ef_certdev, CONST_BYTE_ARRAY(cert + sizeof(cert) - ret, ret));\n            if (ret != PICOKEYS_OK) { return ret; }")
    replace(path, "            file_put_data(ef_counter, CONST_BYTE_ARRAY((uint8_t *)&v, sizeof(v)));", "            int ret = file_put_data(ef_counter, CONST_BYTE_ARRAY((uint8_t *)&v, sizeof(v)));\n            if (ret != PICOKEYS_OK) { return ret; }")
    replace(path, "    ef_pin_admin = file_search_by_fid(EF_PIN_ADMIN, NULL, SPECIFY_EF);", "    ef_pin_admin = file_search_by_fid(EF_PIN_ADMIN, NULL, SPECIFY_EF);\n    if (!ef_pin) { return PICOKEYS_EXEC_ERROR; }")
    replace(path, "        paut.data = file_get_data(ef_authtoken);", "        if (file_get_size(ef_authtoken) != 32 || !file_get_data(ef_authtoken)) { return PICOKEYS_EXEC_ERROR; }\n        paut.data = file_get_data(ef_authtoken);")
    replace(path, "        ppaut.data = file_get_data(ef_pauthtoken);", "        if (file_get_size(ef_pauthtoken) != 32 || !file_get_data(ef_pauthtoken)) { return PICOKEYS_EXEC_ERROR; }\n        ppaut.data = file_get_data(ef_pauthtoken);")
    replace(path, "    ef_largeblob = file_search_by_fid(EF_LARGEBLOB, NULL, SPECIFY_EF);", "    ef_largeblob = file_search_by_fid(EF_LARGEBLOB, NULL, SPECIFY_EF);\n    if (!ef_largeblob) { return PICOKEYS_EXEC_ERROR; }")
    replace(path, "    file_t *ef_dev_state = file_search_by_fid(EF_DEV_STATE, NULL, SPECIFY_EF);\n    if (!file_has_data(ef_dev_state)) {", "    file_t *ef_dev_state = file_search_by_fid(EF_DEV_STATE, NULL, SPECIFY_EF);\n    if (!ef_dev_state) { return PICOKEYS_EXEC_ERROR; }\n    if (!file_has_data(ef_dev_state)) {")
    # 新PINの鍵をFlash上で一時的な形式1に戻さず、暗号処理成功後に形式3だけを保存する。
    replace(fido / 'fido.h', "int encrypt_keydev_f1(const uint8_t keydev[32]);", "int encrypt_keydev_f1(const uint8_t keydev[32]);\nint keycore_store_pin_wrapped_key(const uint8_t keydev[32], const uint8_t pin_token[32]);")
    replace(path, "int scan_files_fido(void) {", "int keycore_store_pin_wrapped_key(const uint8_t keydev[32], const uint8_t pin_token[32]) {\n    uint8_t wrapped[61] = { 0x03 };\n    uint8_t base[32], encoded[32];\n    memcpy(encoded, keydev, sizeof(encoded));\n    derive_kbase(base);\n    int ret = aes_encrypt(CONST_BYTE_ARRAY(base, 32), pico_serial_hash, PICOKEYS_AES_MODE_CBC, BYTE_ARRAY(encoded, sizeof(encoded)));\n    mbedtls_platform_zeroize(base, sizeof(base));\n    if (ret == PICOKEYS_OK) {\n        ret = encrypt_with_aad(pin_token, CONST_BYTE_ARRAY(encoded, sizeof(encoded)), 2, wrapped + 1);\n    }\n    mbedtls_platform_zeroize(encoded, sizeof(encoded));\n    if (ret == PICOKEYS_OK) {\n        ret = file_put_data(ef_keydev, CONST_BYTE_ARRAY(wrapped, sizeof(wrapped)));\n    }\n    mbedtls_platform_zeroize(wrapped, sizeof(wrapped));\n    if (ret == PICOKEYS_OK) { flash_commit(); keydev_unlocked = true; }\n    return ret;\n}\n\nint scan_files_fido(void) {")
    path = fido / 'management.c'
    include_api(path)
    replace(path, '        scan_all();', '        if (scan_all() != PICOKEYS_OK) { return PICOKEYS_EXEC_ERROR; }')
    replace(path, 'static int man_process_apdu(void) {', 'static int man_process_apdu(void) {\n    if (keycore_rng_available() != 0) { return SW_EXEC_ERROR(); }')
    replace(path, '            int r = cmd->cmd_handler();\n            return r;', '            int r = cmd->cmd_handler();\n            if (keycore_rng_available() != 0) { res_APDU_size = 0; return SW_EXEC_ERROR(); }\n            return r;')
    path = fido / 'cbor.c'
    replace(path, 'int cbor_parse(uint8_t cmd, const uint8_t *data, size_t len) {', 'static int cbor_parse_impl(uint8_t cmd, const uint8_t *data, size_t len) {')
    replace(path, 'void *cbor_thread(void *arg);', '''int cbor_parse(uint8_t cmd, const uint8_t *data, size_t len) {
    if (!keycore_fido_available()) { res_APDU_size = 0; return CTAP2_ERR_PROCESSING; }
    int ret = cbor_parse_impl(cmd, data, len);
    if (!keycore_fido_available()) { res_APDU_size = 0; return CTAP2_ERR_PROCESSING; }
    return ret;
}

void *cbor_thread(void *arg);''')
    path = fido / 'cbor_reset.c'
    include_api(path)
    replace(path, '    file_initialize_flash(true);\n    init_fido();', '    if (keycore_rng_reseed() != 0) { return CTAP2_ERR_PROCESSING; }\n    file_initialize_flash(true);\n    if (init_fido() != PICOKEYS_OK) { return CTAP2_ERR_PROCESSING; }')
    path = fido / 'cbor_get_info.c'
    replace(path, '        file_put_data(ef_dev_state, CONST_BYTE_ARRAY(random_bytes_get(32), 32));', '''        uint8_t generated[32];
        if (random_fill_buffer(BYTE_ARRAY(generated, sizeof(generated))) != 0) { return CTAP2_ERR_PROCESSING; }
        int ret = file_put_data(ef_dev_state, CONST_BYTE_ARRAY(generated, sizeof(generated)));
        mbedtls_platform_zeroize(generated, sizeof(generated));
        if (ret != PICOKEYS_OK) { return CTAP2_ERR_PROCESSING; }''')
    path = fido / 'cbor_config.c'
    replace(path, '            random_fill_buffer(BYTE_ARRAY(key_dev_enc, 12));', '            if (random_fill_buffer(BYTE_ARRAY(key_dev_enc, 12)) != 0) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }')
    replace(path, '            resetPersistentPinUvAuthToken();\n            resetPinUvAuthToken();', '            if (resetPersistentPinUvAuthToken() != 0 || resetPinUvAuthToken() != 0) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }')
    path = fido / 'cbor_client_pin.c'
    include_api(path)
    replace(path, '    ret = kdf(protocol, &z, sharedSecret);', '    if (ret == 0) { ret = kdf(protocol, &z, sharedSecret); }')
    replace(path, 'static void resetAuthToken(bool persistent) {', 'static int resetAuthToken(bool persistent) {')
    replace(path, '    random_fill_buffer(BYTE_ARRAY(t, sizeof(t)));\n    file_put_data(ef, CONST_BYTE_ARRAY(t, sizeof(t)));\n    flash_commit();', '''    if (keycore_rng_reseed() != 0 || random_fill_buffer(BYTE_ARRAY(t, sizeof(t))) != 0) { mbedtls_platform_zeroize(t, sizeof(t)); return PICOKEYS_EXEC_ERROR; }
    int ret = file_put_data(ef, CONST_BYTE_ARRAY(t, sizeof(t)));
    mbedtls_platform_zeroize(t, sizeof(t));
    if (ret != PICOKEYS_OK) { return ret; }
    flash_commit();
    return PICOKEYS_OK;''')
    replace(path, '    resetAuthToken(false);\n    paut.permissions = 0;', '    paut.permissions = 0;\n    fido_object_authorization_session_invalidate();\n    if (resetAuthToken(false) != PICOKEYS_OK) { paut.data = NULL; paut.len = 0; return PICOKEYS_EXEC_ERROR; }')
    replace(path, '    resetAuthToken(true);', '    ppaut.permissions = 0;\n    fido_object_authorization_session_invalidate();\n    if (resetAuthToken(true) != PICOKEYS_OK) { ppaut.data = NULL; ppaut.len = 0; return PICOKEYS_EXEC_ERROR; }')
    replace(path, '        random_fill_buffer(BYTE_ARRAY(out, IV_SIZE));', '        if (random_fill_buffer(BYTE_ARRAY(out, IV_SIZE)) != 0) { return PICOKEYS_EXEC_ERROR; }')
    replace(path, '    regenerate();\n    return resetPinUvAuthToken();', '    int ret = regenerate();\n    if (ret != 0) { return ret; }\n    return resetPinUvAuthToken();')
    replace(path, '        initialize();', '        if (initialize() != 0) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }')
    replace(path, '            regenerate();\n            resetPinUvAuthToken();', '            if (regenerate() != 0 || resetPinUvAuthToken() != 0) { mbedtls_platform_zeroize(sharedSecret, sizeof(sharedSecret)); CBOR_ERROR(CTAP2_ERR_PROCESSING); }', 2)
    # PIN保存前に乱数を必要とする処理を完了させる。Flash複数レコードの原子性は別途必要。
    replace(path, "        file_put_data(ef_keydev, CONST_BYTE_ARRAY(tmp_keydev, sizeof(tmp_keydev)));\n        mbedtls_platform_zeroize(tmp_keydev, sizeof(tmp_keydev));\n        flash_commit();", "        ret = file_put_data(ef_keydev, CONST_BYTE_ARRAY(tmp_keydev, sizeof(tmp_keydev)));\n        mbedtls_platform_zeroize(tmp_keydev, sizeof(tmp_keydev));\n        if (ret != PICOKEYS_OK) { return ret; }\n        flash_commit();")
    replace(path, "        file_put_data(ef_pin, CONST_BYTE_ARRAY(hsh, sizeof(hsh)));\n        flash_commit();\n\n        pin_derive_session(CONST_BYTE_ARRAY(dhash, 16), session_pin);\n        ret = check_keydev_encrypted(session_pin);\n        if (ret != PICOKEYS_OK) {\n            CBOR_ERROR(ret);\n        }", "        if (keycore_rng_reseed() != 0) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }\n        uint8_t new_session[32], wrapped[61] = { 0x03 };\n        const uint8_t *old_key = file_get_data(ef_keydev);\n        bool wrap_key = old_key && *old_key == 0x01;\n        pin_derive_session(CONST_BYTE_ARRAY(dhash, 16), new_session);\n        ret = PICOKEYS_OK;\n        if (wrap_key) {\n            if (file_get_size(ef_keydev) != 33) { ret = PICOKEYS_EXEC_ERROR; }\n            else { ret = encrypt_with_aad(new_session, CONST_BYTE_ARRAY(old_key + 1, 32), 2, wrapped + 1); }\n        }\n        if (ret == PICOKEYS_OK) {\n            ret = file_put_data(ef_pin, CONST_BYTE_ARRAY(hsh, sizeof(hsh)));\n            if (ret == PICOKEYS_OK) { flash_commit(); }\n        }\n        if (ret == PICOKEYS_OK && wrap_key) {\n            ret = file_put_data(ef_keydev, CONST_BYTE_ARRAY(wrapped, sizeof(wrapped)));\n            if (ret == PICOKEYS_OK) { flash_commit(); keydev_unlocked = true; }\n        }\n        if (ret == PICOKEYS_OK) { memcpy(session_pin, new_session, sizeof(new_session)); }\n        mbedtls_platform_zeroize(new_session, sizeof(new_session));\n        mbedtls_platform_zeroize(wrapped, sizeof(wrapped));\n        if (ret != PICOKEYS_OK) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }")
    replace(path, "            encrypt_keydev_f1(keydev);", "            if (encrypt_keydev_f1(keydev) != PICOKEYS_OK) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }", 2)
    replace(path, "        // New PIN is valid and verified\n        ret = load_keydev(keydev);\n        if (ret != PICOKEYS_OK) {\n            CBOR_ERROR(CTAP2_ERR_PIN_INVALID);\n        }\n        encrypt_keydev_f1(keydev);\n\n        mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), paddedNewPin, pin_byte_len, dhash);\n        pin_derive_session(CONST_BYTE_ARRAY(dhash, 16), session_pin);\n        ret = check_keydev_encrypted(session_pin);\n        if (ret != PICOKEYS_OK) {\n            CBOR_ERROR(ret);\n        }\n        flash_commit();\n\n        pin_data[0] = MAX_PIN_RETRIES;\n        pin_data[1] = (uint8_t)pin_codepoints;\n        pin_data[2] = 1; // New format indicator\n        pin_derive_verifier(CONST_BYTE_ARRAY(dhash, 16), pin_data + 3);\n\n        if (file_has_data(ef_minpin) && file_get_data(ef_minpin)[1] == 1 && mbedtls_ct_memcmp(pin_data + 3, file_get_data(ef_pin) + 3, 32) == 0) {\n            CBOR_ERROR(CTAP2_ERR_PIN_POLICY_VIOLATION);\n        }\n        file_put_data(ef_pin, CONST_BYTE_ARRAY(pin_data, sizeof(pin_data)));", "        // New PIN is valid and verified\n        ret = load_keydev(keydev);\n        if (ret != PICOKEYS_OK) {\n            CBOR_ERROR(CTAP2_ERR_PIN_INVALID);\n        }\n        mbedtls_md(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), paddedNewPin, pin_byte_len, dhash);\n        pin_data[0] = MAX_PIN_RETRIES;\n        pin_data[1] = (uint8_t)pin_codepoints;\n        pin_data[2] = 1; // New format indicator\n        pin_derive_verifier(CONST_BYTE_ARRAY(dhash, 16), pin_data + 3);\n\n        if (file_has_data(ef_minpin) && file_get_data(ef_minpin)[1] == 1 && mbedtls_ct_memcmp(pin_data + 3, file_get_data(ef_pin) + 3, 32) == 0) {\n            CBOR_ERROR(CTAP2_ERR_PIN_POLICY_VIOLATION);\n        }\n        if (resetPinUvAuthToken() != 0 || resetPersistentPinUvAuthToken() != 0) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }\n        uint8_t new_session[32];\n        pin_derive_session(CONST_BYTE_ARRAY(dhash, 16), new_session);\n        ret = keycore_store_pin_wrapped_key(keydev, new_session);\n        if (ret == PICOKEYS_OK) { memcpy(session_pin, new_session, sizeof(new_session)); }\n        mbedtls_platform_zeroize(new_session, sizeof(new_session));\n        if (ret != PICOKEYS_OK) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }\n        if (file_put_data(ef_pin, CONST_BYTE_ARRAY(pin_data, sizeof(pin_data))) != PICOKEYS_OK) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }")
    replace(path, "        resetPinUvAuthToken();\n        resetPersistentPinUvAuthToken();", "")
    replace(path, '            resetPinUvAuthToken();\n            beginUsingPinUvAuthToken(false);', '            if (resetPinUvAuthToken() != 0) { mbedtls_platform_zeroize(sharedSecret, sizeof(sharedSecret)); CBOR_ERROR(CTAP2_ERR_PROCESSING); }\n            beginUsingPinUvAuthToken(false);')
    replace(path, '        encrypt((uint8_t)pinUvAuthProtocol, sharedSecret, pdata, 32, pinUvAuthToken_enc);', '        if (encrypt((uint8_t)pinUvAuthProtocol, sharedSecret, pdata, 32, pinUvAuthToken_enc) != 0) { mbedtls_platform_zeroize(sharedSecret, sizeof(sharedSecret)); CBOR_ERROR(CTAP2_ERR_PROCESSING); }')
    for name in ('cbor_get_assertion.c', 'cbor_make_credential.c'):
        path = fido / name
        replace(path, '                encrypt((uint8_t)hmacSecretPinUvAuthProtocol, sharedSecret, out1, (uint16_t)(salt_enc.len - poff), hmac_res);', '''                if (encrypt((uint8_t)hmacSecretPinUvAuthProtocol, sharedSecret, out1, (uint16_t)(salt_enc.len - poff), hmac_res) != 0) {
                    mbedtls_platform_zeroize(sharedSecret, sizeof(sharedSecret));
                    mbedtls_platform_zeroize(cred_random, sizeof(cred_random));
                    mbedtls_platform_zeroize(out1, sizeof(out1));
                    CBOR_ERROR(CTAP2_ERR_PROCESSING);
                }''')
    path = fido / 'credential.c'
    include_api(path)
    replace(path, '    random_fill_buffer(BYTE_ARRAY(iv, sizeof(iv)));', '    if (keycore_rng_reseed() != 0 || random_fill_buffer(BYTE_ARRAY(iv, sizeof(iv))) != 0) { mbedtls_platform_zeroize(key, sizeof(key)); *cred_id_len = 0; CBOR_ERROR(CTAP2_ERR_PROCESSING); }')
    # 変更世代の乱数を永続化の前に確保する。失敗時に認証情報を変更しない。
    # 世代が先に変化して保存が失敗した場合は保守的にキャッシュを無効化する。
    replace(fido / 'fido.c', 'int dev_state_update(dev_state_t state) {', 'int dev_state_update(dev_state_t state) {\n    if (keycore_rng_reseed() != 0) { return PICOKEYS_EXEC_ERROR; }')
    replace(path, '    if (ret == PICOKEYS_OK) {\n        ret = resident_container_create_imported(', '    if (ret == PICOKEYS_OK) { ret = dev_state_update(DEV_STATE_CRED_STATE); }\n    if (ret == PICOKEYS_OK) {\n        ret = resident_container_create_imported(')
    replace(path, '        dev_state_update(DEV_STATE_CRED_STATE);\n        flash_commit();', '        flash_commit();')
    path = fido / 'cbor_make_credential.c'
    replace(path, '        if (credential_store(cred_id, cred_id_len, rp_id_hash, cbor_buf, rs) != 0) {', '        if (dev_state_update(DEV_STATE_CRED_STATE) != PICOKEYS_OK) { CBOR_ERROR(CTAP2_ERR_PROCESSING); }\n        if (credential_store(cred_id, cred_id_len, rp_id_hash, cbor_buf, rs) != 0) {')
    replace(path, '        dev_state_update(DEV_STATE_CRED_STATE);\n', '')
    path = fido / 'cbor_cred_mgmt.c'
    for operation in ('credential_resident_delete(ef)', 'credential_resident_update(ef, newcred, newcred_len)'):
        replace(path, f'                if ({operation} != PICOKEYS_OK) {{', f'                if (dev_state_update(DEV_STATE_CRED_STATE) != PICOKEYS_OK) {{ CBOR_ERROR(CTAP2_ERR_PROCESSING); }}\n                if ({operation} != PICOKEYS_OK) {{')
    replace(path, '                dev_state_update(DEV_STATE_CRED_STATE);\n', '', 2)
    path = fido / 'vault.c'
    include_api(path)
    replace(path, '    mbedtls_ecp_keypair_init(&key);\n    int ret = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_CURVE448,', '''    if (keycore_rng_reseed() != 0) {
        mbedtls_platform_zeroize(private_key, VAULT_X448_BYTES);
        mbedtls_platform_zeroize(public_key, VAULT_X448_BYTES);
        return PICOKEYS_EXEC_ERROR;
    }
    mbedtls_ecp_keypair_init(&key);
    int ret = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_CURVE448,''')
    replace(path, '    return private_len == VAULT_X448_BYTES && public_len == VAULT_X448_BYTES ? PICOKEYS_OK : PICOKEYS_WRONG_LENGTH;', '    return PICOKEYS_OK;')
    replace(path, '    mbedtls_ecp_keypair_free(&key);\n    if (ret != 0) {\n        return PICOKEYS_EXEC_ERROR;\n    }', '''    mbedtls_ecp_keypair_free(&key);
    if (ret != 0 || private_len != VAULT_X448_BYTES || public_len != VAULT_X448_BYTES) {
        mbedtls_platform_zeroize(private_key, VAULT_X448_BYTES);
        mbedtls_platform_zeroize(public_key, VAULT_X448_BYTES);
        return ret != 0 ? PICOKEYS_EXEC_ERROR : PICOKEYS_WRONG_LENGTH;
    }''')
    replace(path, '    mbedtls_ecdh_init(&ecdh);\n    mbedtls_ecp_keypair_init(&ours);', '''    if (keycore_rng_available() != 0) {
        mbedtls_platform_zeroize(shared, VAULT_X448_BYTES);
        return PICOKEYS_EXEC_ERROR;
    }
    mbedtls_ecdh_init(&ecdh);
    mbedtls_ecp_keypair_init(&ours);''')
    replace(path, '    if (ret != 0) {\n        return PICOKEYS_EXEC_ERROR;\n    }\n    return shared_len == VAULT_X448_BYTES ? PICOKEYS_OK : PICOKEYS_WRONG_LENGTH;', '''    if (ret != 0 || shared_len != VAULT_X448_BYTES) {
        mbedtls_platform_zeroize(shared, VAULT_X448_BYTES);
        return ret != 0 ? PICOKEYS_EXEC_ERROR : PICOKEYS_WRONG_LENGTH;
    }
    return PICOKEYS_OK;''')
    replace(path, '        random_fill_buffer(BYTE_ARRAY(blob + VAULT_BLOB_HEADER_LEN, nonce_len));\n        if (layer_count == 1) {', '        if (random_fill_buffer(BYTE_ARRAY(blob + VAULT_BLOB_HEADER_LEN, nonce_len)) != 0) { error = CborErrorImproperValue; }\n        else if (layer_count == 1) {')
    replace(path, '        *blob_len = total_len;', '        if (error == CborNoError) { *blob_len = total_len; }')
    replace(path, '        random_fill_buffer(BYTE_ARRAY(vault_enroll_challenge, sizeof(vault_enroll_challenge)));', '        if (random_fill_buffer(BYTE_ARRAY(vault_enroll_challenge, sizeof(vault_enroll_challenge))) != 0) { vault_enrollment_reset(); VAULT_CBOR_ERROR(CTAP2_ERR_PROCESSING); }')
    # 保存庫鍵の保護と新規暗号化出力の前に主要源を再シードする。
    replace(path, 'static int vault_store_key(const uint8_t key[VAULT_KEY_BYTES]) {\n    if (!key || !ef_vault_key) {\n        return PICOKEYS_ERR_NULL_PARAM;\n    }', '''static int vault_store_key(const uint8_t key[VAULT_KEY_BYTES]) {
    if (!key || !ef_vault_key) {
        return PICOKEYS_ERR_NULL_PARAM;
    }
    if (keycore_rng_reseed() != 0) return PICOKEYS_EXEC_ERROR;''')
    replace(path, '        if (random_fill_buffer(BYTE_ARRAY(blob + VAULT_BLOB_HEADER_LEN, nonce_len)) != 0)', '        if (keycore_rng_reseed() != 0 || random_fill_buffer(BYTE_ARRAY(blob + VAULT_BLOB_HEADER_LEN, nonce_len)) != 0)')
    # 登録応答が完成するまで秘密鍵を有効にしない。途中失敗時は登録状態全体を消去する。
    replace(path, '    *ctap_error = 0;\n#define VAULT_CBOR_ERROR', '    bool enrollment_started = false;\n    *ctap_error = 0;\n#define VAULT_CBOR_ERROR')
    replace(path, '        vault_enrollment_clear();\n        if (vault_x448_generate', '        enrollment_started = true;\n        vault_enrollment_clear();\n        if (vault_x448_generate')
    replace(path, '        vault_enroll_active = true;\n#ifndef ENABLE_EMULATION\n        led_set_mode(MODE_BUTTON);\n#endif\n        CBOR_CHECK(cbor_encoder_create_map(&encoder, &mapEncoder, 2));', '        CBOR_CHECK(cbor_encoder_create_map(&encoder, &mapEncoder, 2));')
    replace(path, 'err:\n#undef VAULT_CBOR_ERROR\n    if (*ctap_error != 0) {', 'err:\n#undef VAULT_CBOR_ERROR\n    if (enrollment_started && (*ctap_error != 0 || error != CborNoError)) vault_enrollment_reset();\n    if (*ctap_error != 0) {')
    replace(path, '        error = cbor_encoder_close_container(&encoder, &mapEncoder);\n        if (error != CborNoError) {\n            return error;\n        }', '        error = cbor_encoder_close_container(&encoder, &mapEncoder);\n        if (error != CborNoError) {\n            if (enrollment_started) vault_enrollment_reset();\n            return error;\n        }')
    replace(path, '    *response_handled = true;\n    return CborNoError;', '''    if (enrollment_started) {
        if (keycore_rng_available() != 0) {
            vault_enrollment_reset();
            *resp_size = 0;
            *ctap_error = CTAP2_ERR_PROCESSING;
            return CborNoError;
        }
        vault_enroll_active = true;
#ifndef ENABLE_EMULATION
        led_set_mode(MODE_BUTTON);
#endif
    }
    *response_handled = true;
    return CborNoError;''')
    # 既定の証明書検証を維持し、Vaultで必須のX448曲線だけを追加する。
    replace(path, '        ret = mbedtls_x509_crt_verify(certificate, &ca, NULL, NULL, &flags, NULL, NULL);', '''        mbedtls_x509_crt_profile profile = mbedtls_x509_crt_profile_default;
        profile.allowed_curves |= MBEDTLS_X509_ID_FLAG(MBEDTLS_ECP_DP_CURVE448);
        ret = mbedtls_x509_crt_verify_with_profile(certificate, &ca, NULL, &profile, NULL, &flags, NULL, NULL);''')
    # Mbed TLSのSANは先頭要素にも値を保持する。
    replace(path, '    if (!certificate || !certificate->subject_alt_names.next) {', '    if (!certificate || !certificate->subject_alt_names.buf.p) {')
    replace(path, 'for (mbedtls_x509_sequence *entry = certificate->subject_alt_names.next;', 'for (mbedtls_x509_sequence *entry = &certificate->subject_alt_names;')
    replace(path, '    size_t encrypted_len = packet_len - 2 - certificate_len - 12;', '''    if (certificate_len > packet_len - 2 - 12) {
        vault_enrollment_reset();
        return PICOKEYS_WRONG_LENGTH;
    }
    size_t encrypted_len = packet_len - 2 - certificate_len - 12;''')
    # インポート前に主要源を確認し、復号後の動的確保秘密鍵も消去する。
    replace(path, '        ret = credential_import(&record);', '        ret = keycore_rng_reseed() == 0 ? credential_import(&record) : PICOKEYS_EXEC_ERROR;')
    replace(path, '    CBOR_FREE_BYTE_STRING(private_key);', '    if (private_key.data != NULL) mbedtls_platform_zeroize(private_key.data, private_key.len);\n    CBOR_FREE_BYTE_STRING(private_key);')
    stage_pin_pair(fido, replace)
    stage_pin_migration(fido, replace)
    stage_pin_reject(fido, replace)
    stage_reset_entropy(fido, replace)
    stage_credential_entropy(fido, sdk, replace, include_api)
    # 評価済みでない構成を通常ファームウェアと混在させない。
    with (stage / 'CMakeLists.txt').open('a') as f:
        f.write('''\n# KeyCore isolated entropy evaluation\nif(ENABLE_OATH_APP OR ENABLE_OTP_APP OR ENABLE_EDDSA OR ENABLE_PQC OR USB_ITF_LWIP OR ESP_PLATFORM)
    message(FATAL_ERROR "Entropy evaluation requires the isolated minimal configuration")
endif()
if(NOT ENABLE_EMULATION AND NOT KEYCORE_ENTROPY_EXPERIMENTAL_ROSC)
    message(FATAL_ERROR "Unevaluated hardware entropy must not be used in normal firmware")
endif()
if(KEYCORE_ENTROPY_EXPERIMENTAL_ROSC)
    if(ENABLE_EMULATION OR NOT KEYCORE_MANAGER_NCM_PREVIEW OR KEYCORE_BOARD_DIR OR NOT PICO_BOARD STREQUAL "pico")
        message(FATAL_ERROR "Standalone RP2040 entropy evaluation is frozen (0118)")
    endif()
    target_compile_definitions(pico_fido PRIVATE KEYCORE_ENTROPY_EXPERIMENTAL_ROSC=1)
endif()
target_include_directories(pico_fido PRIVATE "${KEYCORE_ROOT}/auth/entropy")
target_sources(mbedtls PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/pico-keys-sdk/third-party/mbedtls/library/ctr_drbg.c")\ntarget_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/auth/entropy/rng_service.cpp")
''')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stage', type=Path)
    args = parser.parse_args()
    stage_entropy(args.stage)
