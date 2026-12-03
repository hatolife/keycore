"""PIN照合失敗の永続状態を乱数故障から分離する。"""


def stage_pin_reject(fido, replace):
    path = fido / 'fido.h'
    replace(path, 'bool keycore_pin_storage_available(void);', 'bool keycore_pin_storage_available(void);\nint keycore_latch_pin_storage_fault(void);')
    path = fido / 'cbor_client_pin.c'
    replace(path, 'uint8_t new_pin_mismatches = 0;', 'uint8_t new_pin_mismatches = 0;\n\n#include "pin_reject.inc"')
    replace(path, '''    if (file_put_data(ef, CONST_BYTE_ARRAY(pin_data, pin_data_len)) != PICOKEYS_OK) {
        return false;
    }
    // Do not trust the decremented RAM copy until core0 has drained the flash queue.
    if (!flash_commit_sync(PIN_RETRY_COMMIT_TIMEOUT_MS) || file_get_size(ef) != pin_data_len || !file_get_data(ef)) {
        return false;
    }
    return file_get_data(ef)[0] == pin_data[0];''', '''    if (file_put_data(ef, CONST_BYTE_ARRAY(pin_data, pin_data_len)) != PICOKEYS_OK ||
        !flash_commit_sync(PIN_RETRY_COMMIT_TIMEOUT_MS) || file_get_size(ef) != pin_data_len || !file_get_data(ef) ||
        mbedtls_ct_memcmp(file_get_data(ef), pin_data, pin_data_len) != 0) {
        (void)keycore_latch_pin_storage_fault();
        return false;
    }
    return true;''')
    replace(path, '        uint8_t retries = pin_data[0] & PIN_RETRY_COUNT_MASK;\n        bool power_cycle_locked = (pin_data[0] & PIN_RETRY_POWER_CYCLE) != 0;\n', '', 2)
    for wipe in ('', '            mbedtls_platform_zeroize(dhash, sizeof(dhash));\n'):
        old = '''        if (mbedtls_ct_memcmp(dhash, pin_data + off, 32) != 0) {
            if (regenerate() != 0 || resetPinUvAuthToken() != 0) { mbedtls_platform_zeroize(sharedSecret, sizeof(sharedSecret)); CBOR_ERROR(CTAP2_ERR_PROCESSING); }
            mbedtls_platform_zeroize(sharedSecret, sizeof(sharedSecret));
''' + wipe + '''            if (retries == 0) {
                CBOR_ERROR(CTAP2_ERR_PIN_BLOCKED);
            }
            if (power_cycle_locked || ++new_pin_mismatches >= 3) {
                if (!power_cycle_locked) {
                    pin_data[0] |= PIN_RETRY_POWER_CYCLE;
                    if (!persist_pin_retry_counter(ef_pin, pin_data, pin_data_len)) {
                        CBOR_ERROR(CTAP2_ERR_PROCESSING);
                    }
                }
                needs_power_cycle = true;
                CBOR_ERROR(CTAP2_ERR_PIN_AUTH_BLOCKED);
            }
            else {
                CBOR_ERROR(CTAP2_ERR_PIN_INVALID);
            }
        }'''
        replace(path, old, '''        if (mbedtls_ct_memcmp(dhash, pin_data + off, 32) != 0) {
            mbedtls_platform_zeroize(sharedSecret, sizeof(sharedSecret));
''' + wipe + '''            int reject_status = keycore_reject_wrong_pin(pin_data, pin_data_len);
            CBOR_ERROR(reject_status);
        }''')
    path = fido / 'cmd_register.c'
    replace(path, 'int u2f_process_apdu(void) {', 'int u2f_process_apdu(void) {\n    if (!keycore_fido_available()) { res_APDU_size = 0; return SW_EXEC_ERROR(); }')
    replace(path, '                int r = cmd->cmd_handler();\n                return r;', '                int r = cmd->cmd_handler();\n                if (!keycore_fido_available()) { res_APDU_size = 0; return SW_EXEC_ERROR(); }\n                return r;')
