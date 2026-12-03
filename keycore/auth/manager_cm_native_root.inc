#include "manager_cm_native.h"
#if defined(KEYCORE_NATIVE_CM_EXPERIMENT) && KEYCORE_NATIVE_CM_EXPERIMENT
/* 現用v3ラッピングを明示的なPIN由来鍵で解除する。標準FIDOのグローバル鍵・解除状態は変更しない。 */
int keycore_cm_load_root(const uint8_t wrapping[32], uint8_t root[32]) {
    if (!root) {
        return PICOKEYS_ERR_NULL_PARAM;
    }
    mbedtls_platform_zeroize(root, 32);
    if (!wrapping || has_keydev_dec || !file_has_data(ef_keydev) || file_get_size(ef_keydev) != 61 || *file_get_data(ef_keydev) != 3) {
        return PICOKEYS_WRONG_DATA;
    }
    int ret = decrypt_with_aad(wrapping, CONST_BYTE_ARRAY(file_get_data(ef_keydev) + 1, 60), PIN_KDF_V2, root);
    if (ret == PICOKEYS_OK) {
        uint8_t kbase[32] = {0};
        derive_kbase(kbase);
        ret = aes_decrypt(CONST_BYTE_ARRAY(kbase, sizeof(kbase)), pico_serial_hash, PICOKEYS_AES_MODE_CBC, BYTE_ARRAY(root, 32));
        mbedtls_platform_zeroize(kbase, sizeof(kbase));
    }
    if (ret != PICOKEYS_OK) {
        mbedtls_platform_zeroize(root, 32);
    }
    return ret;
}
#endif
