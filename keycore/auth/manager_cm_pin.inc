/* Included only in the pinned Pico Fido cbor_client_pin.c translation unit. */
/* PIN試行数は標準CTAPとManagerで共有し、照合より前に確定する。 */
static int keycore_pin_consume_retry(uint8_t pin_data[PIN_DATA_LEN], uint16_t *len) {
    if (!load_pin_data(ef_pin, pin_data, len)) {
        return CTAP2_ERR_PROCESSING;
    }
    if ((pin_data[0] & PIN_RETRY_COUNT_MASK) == 0) {
        return CTAP2_ERR_PIN_BLOCKED;
    }
    pin_data[0] = (uint8_t)((pin_data[0] & PIN_RETRY_POWER_CYCLE) | ((pin_data[0] & PIN_RETRY_COUNT_MASK) - 1));
    return persist_pin_retry_counter(ef_pin, pin_data, *len) ? 0 : CTAP2_ERR_PROCESSING;
}

/* 標準CTAPの従来形式移行と試行数の復元は既存呼出し側が行う。 */
static int keycore_pin_verify_consumed(const uint8_t hash[16], uint8_t pin_data[PIN_DATA_LEN], uint16_t len, uint8_t *off) {
    uint8_t verifier[32] = {0};
    *off = 3;
    if (len == PIN_LEGACY_DATA_LEN) {
        *off = 2;
        double_hash_pin(CONST_BYTE_ARRAY(hash, 16), verifier);
    }
    else {
        pin_derive_verifier(CONST_BYTE_ARRAY(hash, 16), verifier);
    }
    bool match = mbedtls_ct_memcmp(verifier, pin_data + *off, sizeof(verifier)) == 0;
    mbedtls_platform_zeroize(verifier, sizeof(verifier));
    if (match) {
        return needs_power_cycle ? CTAP2_ERR_PIN_AUTH_BLOCKED : 0;
    }
    /* 誤PIN時は標準トークンも失効させる。新規標準トークンは発行しない。 */
    regenerate();
    resetPinUvAuthToken();
    if ((pin_data[0] & PIN_RETRY_COUNT_MASK) == 0) {
        return CTAP2_ERR_PIN_BLOCKED;
    }
    if ((pin_data[0] & PIN_RETRY_POWER_CYCLE) || ++new_pin_mismatches >= 3) {
        if (!(pin_data[0] & PIN_RETRY_POWER_CYCLE)) {
            pin_data[0] |= PIN_RETRY_POWER_CYCLE;
            if (!persist_pin_retry_counter(ef_pin, pin_data, len)) {
                needs_power_cycle = true;
                return CTAP2_ERR_PROCESSING;
            }
        }
        needs_power_cycle = true;
        return CTAP2_ERR_PIN_AUTH_BLOCKED;
    }
    return CTAP2_ERR_PIN_INVALID;
}

#if defined(KEYCORE_NATIVE_CM_EXPERIMENT) && KEYCORE_NATIVE_CM_EXPERIMENT
#ifndef ENABLE_EMULATION
#error Native CM PIN experiment is not enabled for product builds
#endif
/* 内部試験専用。独立CM用の復号材料を導出するだけで、標準トークンや解除状態を設定しない。 */
/* 呼出し側は全FIDO経路の排他・Secure所有者認証・出力鍵の寿命管理を保証する。 */
int keycore_cm_verify_pin(const uint8_t *pin, size_t size, uint8_t out[32]);
int keycore_cm_verify_pin(const uint8_t *pin, size_t size, uint8_t out[32]) {
    uint8_t pin_data[PIN_DATA_LEN] = {0}, hash[32] = {0}, candidate[32] = {0}, root[32] = {0};
    uint16_t len = 0;
    uint8_t off = 0;
    int result = CTAP2_ERR_PROCESSING;
    if (!out) {
        return CTAP1_ERR_INVALID_PARAMETER;
    }
    mbedtls_platform_zeroize(out, 32);
    if (!pin || !size || size > 63 || memchr(pin, 0, size)) {
        result = CTAP1_ERR_INVALID_PARAMETER;
        goto done;
    }
    if (!file_has_data(ef_pin)) {
        result = CTAP2_ERR_PIN_NOT_SET;
        goto done;
    }
    if (pin_power_cycle_locked()) {
        result = CTAP2_ERR_PIN_AUTH_BLOCKED;
        goto done;
    }
    /* 旧形式は標準CTAPで移行する。Managerからの鍵移行は行わない。 */
    if (!load_pin_data(ef_pin, pin_data, &len) || len != PIN_DATA_LEN || pin_data[2] != 1 ||
        !file_has_data(ef_keydev) || file_get_size(ef_keydev) != 61 || *file_get_data(ef_keydev) != 3) {
        goto done;
    }
    file_t *minpin = file_search_by_fid(EF_MINPINLEN, NULL, SPECIFY_EF);
    if (file_has_data(minpin) && (file_get_size(minpin) < 2 || file_get_data(minpin)[1] == 1)) {
        result = CTAP2_ERR_PIN_POLICY_VIOLATION;
        goto done;
    }
    result = keycore_pin_consume_retry(pin_data, &len);
    if (result != 0) {
        goto done;
    }
    if (mbedtls_sha256(pin, size, hash, 0) != 0) {
        result = CTAP2_ERR_PROCESSING;
        goto done;
    }
    result = keycore_pin_verify_consumed(hash, pin_data, len, &off);
    if (result != 0) {
        goto done;
    }
    pin_derive_session(CONST_BYTE_ARRAY(hash, 16), candidate);
    /* 現用のラッピングを認証付き復号できることも確認する。 */
    if (off != 3 || decrypt_with_aad(candidate, CONST_BYTE_ARRAY(file_get_data(ef_keydev) + 1, 60), 2, root) != PICOKEYS_OK) {
        result = CTAP2_ERR_PROCESSING;
        goto done;
    }
    pin_data[0] = MAX_PIN_RETRIES;
    if (!persist_pin_retry_counter(ef_pin, pin_data, len) || mbedtls_ct_memcmp(file_get_data(ef_pin), pin_data, len) != 0) {
        result = CTAP2_ERR_PROCESSING;
        goto done;
    }
    new_pin_mismatches = 0;
    memcpy(out, candidate, 32);
    result = 0;
done:
    mbedtls_platform_zeroize(pin_data, sizeof(pin_data));
    mbedtls_platform_zeroize(hash, sizeof(hash));
    mbedtls_platform_zeroize(candidate, sizeof(candidate));
    mbedtls_platform_zeroize(root, sizeof(root));
    return result;
}
#endif
