/* 隔離ホスト試験専用。登録直後の認証情報を独立CM鍵で読み出す。 */
#if !defined(ENABLE_EMULATION) || !defined(KEYCORE_NATIVE_CM_EXPERIMENT) || defined(NDEBUG)
#error Native CM read selftest requires experimental emulator
#endif
#include "manager_cm_native.h"
#include <assert.h>
static void keycore_test_native_cm_read(const uint8_t *id, const uint8_t *rp, size_t rp_len, const uint8_t *user, size_t user_len) {
    const uint8_t pin[] = "24681357";
    uint8_t wrapping[32] = {0}, root[32] = {0}, standard[32] = {0}, previous[32];
    memcpy(previous, session_pin, sizeof(previous));
    bool unlocked = keydev_unlocked, in_use = paut.in_use;
    uint8_t permissions = paut.permissions;
    assert(keycore_cm_verify_pin(pin, sizeof(pin) - 1, wrapping) == 0);
    assert(keycore_cm_load_root(wrapping, root) == PICOKEYS_OK);
    assert(load_keydev(standard) == PICOKEYS_OK && memcmp(root, standard, 32) == 0);
    unsigned matches = 0, empty = 0;
    keycore_cm_native_row row;
    for (unsigned i = 0; i < MAX_RESIDENT_CREDENTIALS; ++i) {
        if (!file_has_data(file_search(EF_CRED + i))) {
            ++empty;
            assert(keycore_cm_read_slot(wrapping, (uint8_t)i, &row) != PICOKEYS_OK);
            continue;
        }
        assert(keycore_cm_read_slot(wrapping, (uint8_t)i, &row) == PICOKEYS_OK);
        if (row.credential_len == CRED_RESIDENT_LEN && memcmp(row.credential, id, CRED_RESIDENT_LEN) == 0) {
            ++matches;
            assert(row.rp_len == rp_len && memcmp(row.rp, rp, rp_len) == 0);
            assert(row.user_len == user_len && memcmp(row.user, user, user_len) == 0);
            assert(row.account_len == 7 && memcmp(row.account, "account", 7) == 0);
            assert(row.name_len == 4 && memcmp(row.name, "name", 4) == 0);
            wrapping[0] ^= 1;
            assert(keycore_cm_read_slot(wrapping, (uint8_t)i, &row) != PICOKEYS_OK);
            for (size_t j = 0; j < sizeof(row); ++j) { assert(((const uint8_t *)&row)[j] == 0); }
            wrapping[0] ^= 1;
        }
    }
    assert(matches == 1 && empty > 0);
    assert(memcmp(previous, session_pin, 32) == 0 && keydev_unlocked == unlocked && paut.in_use == in_use && paut.permissions == permissions);
    mbedtls_platform_zeroize(&row, sizeof(row));
    mbedtls_platform_zeroize(wrapping, sizeof(wrapping));
    mbedtls_platform_zeroize(root, sizeof(root));
    mbedtls_platform_zeroize(standard, sizeof(standard));
    mbedtls_platform_zeroize(previous, sizeof(previous));
    printf("KeyCore native CM row selftest PASS\n");
}
