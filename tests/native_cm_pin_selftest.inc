/* 隔離エミュレーター専用。通常の製品ステージには挿入しない。 */
#if !defined(ENABLE_EMULATION) || !defined(KEYCORE_NATIVE_CM_EXPERIMENT) || defined(NDEBUG)
#error Native CM selftest requires the experimental emulator
#endif
#include <assert.h>
static void keycore_test_native_cm_pin(void) {
    const uint8_t correct[] = "13572468", wrong[] = "87654321";
    uint8_t derived[32] = {0}, previous[32];
    memcpy(previous, session_pin, sizeof(previous));
    /* 正しいPINで標準トークン・解除状態を変えず、同じ復号材料を得る。 */
    uint8_t permissions = paut.permissions;
    bool unlocked = keydev_unlocked, in_use = paut.in_use;
    assert(keycore_cm_verify_pin(correct, sizeof(correct) - 1, derived) == 0);
    assert(mbedtls_ct_memcmp(previous, derived, 32) == 0);
    assert(mbedtls_ct_memcmp(previous, session_pin, 32) == 0);
    assert(paut.permissions == permissions && paut.in_use == in_use && keydev_unlocked == unlocked);
    assert((*file_get_data(ef_pin) & PIN_RETRY_COUNT_MASK) == MAX_PIN_RETRIES);
    /* 誤PINを1回消費し、失敗時に出力を全消去する。 */
    assert(keycore_cm_verify_pin(wrong, sizeof(wrong) - 1, derived) == CTAP2_ERR_PIN_INVALID);
    assert((*file_get_data(ef_pin) & PIN_RETRY_COUNT_MASK) == MAX_PIN_RETRIES - 1);
    for (size_t i = 0; i < sizeof(derived); ++i) { assert(derived[i] == 0); }
    /* 標準のハッシュ照合とManagerで同じ試行数を使う。 */
    uint8_t data[PIN_DATA_LEN], hash[32], off = 0;
    uint16_t len = 0;
    assert(mbedtls_sha256(wrong, sizeof(wrong) - 1, hash, 0) == 0);
    assert(keycore_pin_consume_retry(data, &len) == 0);
    assert(keycore_pin_verify_consumed(hash, data, len, &off) == CTAP2_ERR_PIN_INVALID);
    assert((*file_get_data(ef_pin) & PIN_RETRY_COUNT_MASK) == MAX_PIN_RETRIES - 2);
    assert(keycore_cm_verify_pin(correct, sizeof(correct) - 1, derived) == 0);
    assert((*file_get_data(ef_pin) & PIN_RETRY_COUNT_MASK) == MAX_PIN_RETRIES && new_pin_mismatches == 0);
    assert(mbedtls_ct_memcmp(previous, derived, 32) == 0);
    /* 2経路を交互に使っても3回の誤PINで共通ロックされる。 */
    assert(keycore_cm_verify_pin(wrong, sizeof(wrong) - 1, derived) == CTAP2_ERR_PIN_INVALID);
    assert(keycore_pin_consume_retry(data, &len) == 0);
    assert(keycore_pin_verify_consumed(hash, data, len, &off) == CTAP2_ERR_PIN_INVALID);
    assert(keycore_cm_verify_pin(wrong, sizeof(wrong) - 1, derived) == CTAP2_ERR_PIN_AUTH_BLOCKED);
    assert(needs_power_cycle && (*file_get_data(ef_pin) & PIN_RETRY_POWER_CYCLE));
    assert((*file_get_data(ef_pin) & PIN_RETRY_COUNT_MASK) == MAX_PIN_RETRIES - 3);
    assert(keycore_cm_verify_pin(correct, sizeof(correct) - 1, derived) == CTAP2_ERR_PIN_AUTH_BLOCKED);
    assert((*file_get_data(ef_pin) & PIN_RETRY_COUNT_MASK) == MAX_PIN_RETRIES - 3);
    for (size_t i = 0; i < sizeof(derived); ++i) { assert(derived[i] == 0); }
    mbedtls_platform_zeroize(derived, sizeof(derived));
    mbedtls_platform_zeroize(previous, sizeof(previous));
    mbedtls_platform_zeroize(data, sizeof(data));
    mbedtls_platform_zeroize(hash, sizeof(hash));
    printf("KeyCore native CM PIN selftest PASS\n");
}
