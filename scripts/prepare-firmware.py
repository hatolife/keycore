#!/usr/bin/env python3
import argparse
from pathlib import Path
import shutil


def replace_once(path, old, new):
    text = path.read_text()
    if text.count(old) != 1:
        raise RuntimeError(f"Unexpected upstream content: {path}")
    path.write_text(text.replace(old, new, 1))


def add_configuration_hid(sdk):
    # 第3 HIDはFeature Report専用とし、FIDO処理に流さない。
    usb = sdk / 'src/usb/usb.c'
    replace_once(usb, 'uint8_t ITF_HID_TOTAL = 0;', 'uint8_t ITF_HID_TOTAL = 0;\n    uint8_t ITF_HID_CONFIG = ITF_INVALID, ITF_CONFIG = ITF_INVALID;')
    replace_once(usb, '#endif\n#ifdef USB_ITF_CCID\n    if (enabled_usb_itf & PHY_USB_ITF_CCID) {', '    ITF_HID_CONFIG = ITF_HID_TOTAL++;\n    ITF_CONFIG = ITF_TOTAL++;\n#endif\n#ifdef USB_ITF_CCID\n    if (enabled_usb_itf & PHY_USB_ITF_CCID) {')
    header = sdk / 'src/usb/usb.h'
    replace_once(header, 'extern uint8_t ITF_HID_TOTAL;', 'extern uint8_t ITF_HID_TOTAL;\n    extern uint8_t ITF_HID_CONFIG, ITF_CONFIG;')
    config = sdk / 'src/usb/tusb_config.h'
    replace_once(config, '#define CFG_TUD_HID               2', '#define CFG_TUD_HID               3')
    desc = sdk / 'src/usb/usb_descriptors.c'
    replace_once(desc, '+ TUD_HID_INOUT_DESC_LEN + TUD_HID_DESC_LEN', '+ TUD_HID_INOUT_DESC_LEN + 2 * TUD_HID_DESC_LEN')
    replace_once(desc, '    EPNUM_HID_KB,', '    EPNUM_HID_KB,\n    EPNUM_HID_CONFIG,')
    replace_once(desc, 'uint8_t const desc_hid_report_kb[] = {', '''/* Vendor page 0xff44, usage 1, 16-byte Feature Report, no Report ID. */
uint8_t const desc_hid_report_config[] = {
    0x06, 0x44, 0xff, 0x09, 0x01, 0xa1, 0x01, 0x15, 0x00, 0x26, 0xff, 0x00,
    0x75, 0x08, 0x95, 0x10, 0x09, 0x01, 0xb1, 0x02, 0xc0
};
uint8_t const desc_hid_report_kb[] = {''')
    replace_once(desc, '        return desc_hid_report_kb;\n    }', '        return desc_hid_report_kb;\n    }\n    else if (itf == ITF_HID_CONFIG) {\n        return desc_hid_report_config;\n    }')
    replace_once(desc, '        p += sizeof(desc_kb);\n    }', '''        p += sizeof(desc_kb);
    }
    if (ITF_CONFIG != ITF_INVALID) {
        TUSB_DESC_TOTAL_LEN += TUD_HID_DESC_LEN;
        const uint8_t desc_cfg[] = { TUD_HID_DESCRIPTOR(ITF_CONFIG, 0, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_report_config), (uint8_t)TUSB_DIR_IN_MASK | EPNUM_HID_CONFIG, 16, 10) };
        memcpy(p, desc_cfg, sizeof(desc_cfg));
        p += sizeof(desc_cfg);
    }''')
    hid = sdk / 'src/usb/hid/hid.c'
    get_signature = 'uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) {'
    set_signature = 'void tud_hid_set_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t const *buffer, uint16_t bufsize) {'
    replace_once(hid, get_signature, 'extern uint16_t keycore_config_get(uint8_t*, uint16_t);\n' + get_signature + '''
    if (itf == ITF_HID_CONFIG) {
        if (report_id != 0 || report_type != HID_REPORT_TYPE_FEATURE) { return 0; }
        return keycore_config_get(buffer, reqlen);
    }''')
    replace_once(hid, set_signature, 'extern void keycore_config_set(const uint8_t*, uint16_t);\n' + set_signature + '''
    if (itf == ITF_HID_CONFIG) {
        if (report_id == 0 && report_type == HID_REPORT_TYPE_FEATURE) { keycore_config_set(buffer, bufsize); }
        else { keycore_config_set(NULL, 0); }
        return;
    }''')


def add_pin_secret_cleanup(stage):
    # 固定版のPIN処理で、局所秘密をreturn/gotoによる終了時にも消去する。
    # 既存の明示消去とCTAPのトークン寿命・永続状態は維持する。
    path = stage / 'src/fido/cbor_client_pin.c'
    replace_once(path, '#include "object_authorization.h"', '#include "object_authorization.h"\n#include "pin_secret_cleanup.h"\nKEYCORE_PIN_WIPE_SIZE(padded, 256 + IV_SIZE)')
    changes = (
        ('    uint8_t buf[32];', '    uint8_t buf[32] KEYCORE_PIN_WIPE(32);', 1),
        ('    uint8_t t[32];', '    uint8_t t[32] KEYCORE_PIN_WIPE(32);', 1),
        ('        uint8_t sharedSecret[64];', '        uint8_t sharedSecret[64] KEYCORE_PIN_WIPE(64);', 3),
        ('        uint8_t paddedNewPin[256 + IV_SIZE] = { 0 };', '        uint8_t paddedNewPin[256 + IV_SIZE] KEYCORE_PIN_WIPE(padded) = { 0 };', 2),
        ('        uint8_t hsh[35], dhash[32];', '        uint8_t hsh[35] KEYCORE_PIN_WIPE(35), dhash[32] KEYCORE_PIN_WIPE(32);', 1),
        ('        uint8_t pin_data[PIN_DATA_LEN];', '        uint8_t pin_data[PIN_DATA_LEN] KEYCORE_PIN_WIPE(35);', 2),
        ('        uint8_t dhash[32], off = 3;', '        uint8_t dhash[32] KEYCORE_PIN_WIPE(32), off = 3;', 2),
        ('        uint8_t paddedNewPin[64], poff =', '        uint8_t paddedNewPin[64] KEYCORE_PIN_WIPE(64), poff =', 1),
    )
    text = path.read_text()
    for old, new, count in changes:
        if text.count(old) != count:
            raise RuntimeError(f"Unexpected PIN secret declaration: {path}: {old}")
        text = text.replace(old, new)
    path.write_text(text)


def add_credential_secret_cleanup(stage):
    # CBORエラーはgoto errを使用する。関数スコープの鍵は最初に宣言する。
    for filename, signature in (
        ('cbor_make_credential.c', 'int cbor_make_credential(const uint8_t *data, size_t len) {'),
        ('cbor_get_assertion.c', 'int cbor_get_assertion(const uint8_t *data, size_t len, bool next) {'),
    ):
        path = stage / 'src/fido' / filename
        replace_once(path, '#include "crypto_utils.h"', '#include "crypto_utils.h"\n#include "pin_secret_cleanup.h"')
        replace_once(path, '    uint8_t largeBlobKey[32] = {0};\n', '')
        replace_once(path, signature, signature + '\n    uint8_t largeBlobKey[32] KEYCORE_PIN_WIPE(32) = {0};')
        for old, new in (
            ('uint8_t sharedSecret[64] = {0};', 'uint8_t sharedSecret[64] KEYCORE_PIN_WIPE(64) = {0};'),
            ('uint8_t salt_dec[64] = {0};', 'uint8_t salt_dec[64] KEYCORE_PIN_WIPE(64) = {0};'),
            ('uint8_t cred_random[64] = {0}, *crd = NULL;', 'uint8_t cred_random[64] KEYCORE_PIN_WIPE(64) = {0}, *crd = NULL;'),
            ('uint8_t out1[64] = {0}, hmac_res[80] = {0};', 'uint8_t out1[64] KEYCORE_PIN_WIPE(64) = {0}, hmac_res[80] = {0};'),
        ):
            replace_once(path, old, new)
        if filename == 'cbor_make_credential.c':
            replace_once(path, 'uint8_t key[32] = {0};', 'uint8_t key[32] KEYCORE_PIN_WIPE(32) = {0};')

    path = stage / 'src/fido/fido.c'
    replace_once(path, '#include "crypto_utils.h"', '#include "crypto_utils.h"\n#include "pin_secret_cleanup.h"\nKEYCORE_PIN_WIPE_SIZE(67, 67)')
    replace_once(path, 'uint8_t hmac[32], d[32];', 'uint8_t hmac[32], d[32] KEYCORE_PIN_WIPE(32);')
    replace_once(path, 'uint8_t outk[67] = { 0 };', 'uint8_t outk[67] KEYCORE_PIN_WIPE(67) = { 0 };')
    replace_once(path, 'uint8_t cert[2048], outk[32];', 'uint8_t cert[2048], outk[32] KEYCORE_PIN_WIPE(32);')


def add_remaining_secret_cleanup(stage):
    # PINの検証用HMACと起動時のトークン一時コピーを消去する。
    path = stage / 'src/fido/cbor_client_pin.c'
    old = '    uint8_t hmac[32];'
    text = path.read_text()
    if text.count(old) != 2:
        raise RuntimeError(f"Unexpected PIN HMAC declarations: {path}")
    path.write_text(text.replace(old, '    uint8_t hmac[32] KEYCORE_PIN_WIPE(32);'))
    # 初回CBOR解析の失敗からerrへ進んでも、初期化済みの鍵だけを消去する。
    replace_once(path, '    uint8_t keydev[32] = {0};\n', '')
    signature = 'int cbor_client_pin(const uint8_t *data, size_t len) {'
    replace_once(path, signature, signature + '\n    uint8_t keydev[32] KEYCORE_PIN_WIPE(32) = {0};')

    path = stage / 'src/fido/fido.c'
    old = '            uint8_t t[32];'
    text = path.read_text()
    if text.count(old) != 2:
        raise RuntimeError(f"Unexpected startup token declarations: {path}")
    path.write_text(text.replace(old, '            uint8_t t[32] KEYCORE_PIN_WIPE(32);'))

    # Vaultのベンダー応答エンコード失敗でも、局所の保存庫鍵を破棄する。
    path = stage / 'src/fido/vault.c'
    replace_once(path, '#include "vault.h"', '#include "vault.h"\n#include "pin_secret_cleanup.h"\nKEYCORE_PIN_WIPE_SIZE(vault_key, VAULT_KEY_BYTES)')
    old = '        uint8_t kvault[VAULT_KEY_BYTES] = {0};'
    text = path.read_text()
    if text.count(old) != 2:
        raise RuntimeError(f"Unexpected Vault local key declarations: {path}")
    path.write_text(text.replace(old, '        uint8_t kvault[VAULT_KEY_BYTES] KEYCORE_PIN_WIPE(vault_key) = {0};'))


def add_owned_buffer_cleanup(stage):
    # ヒープの認証データは割当時のサイズを保持し、解放直前に消去する。
    for filename in ('cbor_make_credential.c', 'cbor_get_assertion.c'):
        path = stage / 'src/fido' / filename
        replace_once(path, '    uint8_t *aut_data = NULL;', '    uint8_t *aut_data = NULL;\n    size_t aut_data_size = 0;')
        release = '        mbedtls_ecp_keypair_free(&ekey);\n' if filename == 'cbor_make_credential.c' else ''
        replace_once(path, '    aut_data = (uint8_t *) calloc(1, aut_data_len + clientDataHash.len);',
                     '    if (clientDataHash.len > SIZE_MAX - aut_data_len) {\n' + release +
                     '        CBOR_ERROR(CTAP2_ERR_PROCESSING);\n    }\n'
                     '    aut_data_size = aut_data_len + clientDataHash.len;\n'
                     '    aut_data = (uint8_t *) calloc(1, aut_data_size);\n'
                     '    if (!aut_data) {\n' + release +
                     '        CBOR_ERROR(CTAP2_ERR_PROCESSING);\n    }')
        replace_once(path, '    if (aut_data) {\n        free(aut_data);',
                     '    if (aut_data) {\n        mbedtls_platform_zeroize(aut_data, aut_data_size);\n        free(aut_data);')
        if filename == 'cbor_make_credential.c':
            replace_once(path, '        CBOR_FREE_BYTE_STRING(extensions.credBlob);',
                         '        if (extensions.credBlob.data && !extensions.credBlob.nofree) {\n'
                         '            mbedtls_platform_zeroize(extensions.credBlob.data, extensions.credBlob.len);\n        }\n'
                         '        CBOR_FREE_BYTE_STRING(extensions.credBlob);')
        else:
            replace_once(path, '    if (datax) {\n        free(datax);',
                         '    if (datax) {\n        mbedtls_platform_zeroize(datax, lenx);\n        free(datax);')
            replace_once(path, '#include "pin_secret_cleanup.h"', '#include "pin_secret_cleanup.h"\nKEYCORE_PIN_WIPE_SIZE(512, 512)')
            replace_once(path, '    uint8_t ext[512] = {0};\n', '')
            replace_once(path, 'int cbor_get_assertion(const uint8_t *data, size_t len, bool next) {',
                         'int cbor_get_assertion(const uint8_t *data, size_t len, bool next) {\n    uint8_t ext[512] KEYCORE_PIN_WIPE(512) = {0};')

    path = stage / 'src/fido/credential.c'
    replace_once(path, '            CBOR_FREE_BYTE_STRING(cred->extensions.credBlob);',
                 '            if (cred->extensions.credBlob.data && !cred->extensions.credBlob.nofree) {\n'
                 '                mbedtls_platform_zeroize(cred->extensions.credBlob.data, cred->extensions.credBlob.len);\n            }\n'
                 '            CBOR_FREE_BYTE_STRING(cred->extensions.credBlob);')

    # KEEPALIVEには独立したゼロ初期化済みフレームを使う。進行中の応答には触れない。
    path = stage / 'pico-keys-sdk/src/usb/hid/hid.c'
    replace_once(path, '    CTAPHID_FRAME *resp = (CTAPHID_FRAME *) (hid_tx[ITF_HID_CTAP].buffer + sizeof(hid_tx[ITF_HID_CTAP].buffer) - 64);\n    //memset(ctap_resp, 0, sizeof(CTAPHID_FRAME));',
                 '    CTAPHID_FRAME frame = {0};\n    CTAPHID_FRAME *resp = &frame;')


def fix_usb_bcd(sdk):
    # BOSを提供しない構成ではUSB 2.00を宣言する。
    desc = sdk / 'src/usb/usb_descriptors.c'
    replace_once(desc, '''#if defined(PICO_PLATFORM) || defined(ESP_PLATFORM)
#define USB_BCD   0x0210
#else
#define USB_BCD   0x0110
#endif''', '''#if defined(PICO_PLATFORM) || defined(ESP_PLATFORM)
#ifdef USB_ITF_WCID
#define USB_BCD   0x0210
#else
#define USB_BCD   0x0200
#endif
#else
#define USB_BCD   0x0110
#endif''')


def add_usb_bootsel(sdk):
    usb = sdk / 'src/usb/usb.c'
    replace_once(usb, '#include "usb.h"', '#include "usb.h"\n#include "usb_bootsel.h"')
    replace_once(usb, '    card_locked_itf = ITF_TOTAL;\n    if (timeout_counter == NULL)',
                 '    keycore_usb_bootsel_itf = ITF_TOTAL++;\n    card_locked_itf = ITF_TOTAL;\n    if (timeout_counter == NULL)')
    replace_once(usb, 'uint32_t timeout = 0;', '''bool keycore_usb_bootsel_ready(void) {
    return !is_busy() && keycore_usb_bootsel_flash_idle();
}

void keycore_usb_bootsel_reboot(void) {
    usb_secure_reboot_now();
}

uint32_t timeout = 0;''')
    replace_once(usb, '''#ifndef USB_ITF_CCID
#include "device/usbd_pvt.h"
usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *driver_count) {
    *driver_count = 0;
    return NULL;
}
#endif''', '')
    desc = sdk / 'src/usb/usb_descriptors.c'
    replace_once(desc, '#include "usb.h"', '#include "usb.h"\n#include "usb_bootsel.h"')
    replace_once(desc, 'MAX_TUSB_DESC_TOTAL_LEN = (TUD_CONFIG_DESC_LEN',
                 'MAX_TUSB_DESC_TOTAL_LEN = (TUD_CONFIG_DESC_LEN + KEYCORE_USB_BOOTSEL_DESC_LEN')
    replace_once(desc, '    desc_config[2] = TUSB_DESC_TOTAL_LEN & 0xFF;', '''    const uint8_t desc_bootsel[] = { KEYCORE_USB_BOOTSEL_DESCRIPTOR(keycore_usb_bootsel_itf) };
    memcpy(p, desc_bootsel, sizeof(desc_bootsel));
    TUSB_DESC_TOTAL_LEN += sizeof(desc_bootsel);
    desc_config[2] = TUSB_DESC_TOTAL_LEN & 0xFF;''')
    flash = sdk / 'src/fs/low_flash.c'
    replace_once(flash, '#include "picokeys.h"', '#include "picokeys.h"\n#include "usb_bootsel.h"')
    replace_once(flash, 'bool flash_available = false;', '''bool flash_available = false;

bool keycore_usb_bootsel_flash_idle(void) {
    if (!mutex_try_enter(&mtx_flash, NULL)) {
        return false;
    }
    bool idle = !flash_available && ready_pages == 0;
    mutex_exit(&mtx_flash);
    return idle;
}''')


def prepare(source, stage, integrated, manager_ncm=False, usb_bootsel=False):
    if manager_ncm and not integrated:
        raise ValueError('Manager NCM preview requires integrated mode')
    if usb_bootsel and manager_ncm:
        raise ValueError('USB BOOTSEL requires a build without Manager NCM')
    # 元の上流作業ツリーは変更しない。
    shutil.copytree(source, stage, ignore=shutil.ignore_patterns('.git'))
    add_pin_secret_cleanup(stage)
    add_credential_secret_cleanup(stage)
    add_remaining_secret_cleanup(stage)
    add_owned_buffer_cleanup(stage)
    sdk = stage / 'pico-keys-sdk'
    fix_usb_bcd(sdk)
    button = sdk / 'src/button.c'
    replace_once(button, '#include "button.h"', '#include "button.h"\n#include "presence.h"')
    # 物理承認の省略を許さず、要求後の新規操作を要求する。
    replace_once(button, '''    if (button_timeout == 0 && !force_button_wait) {
        signal_emit(SIGNAL_USER_PRESENCE_COMPLETED);
        return 0;
    }
''', '')
    replace_once(button, '    bool button_pressed = picok_board_button_read();', '    keycore_presence_t presence = {0};\n    bool accepted = false;')
    text = button.read_text()
    start = text.index('    while (button_pressed == false && cancel_button == false) {')
    end = text.index('    led_set_mode(led_mode);', start)
    replace_once(button, text[start:end], '''    while (!accepted && !cancel_button) {
        execute_tasks();
        uint32_t now = board_millis();
        if (now - start_button >= button_timeout) {
            timeout = true;
            break;
        }
        if ((int32_t)(now - next_button_poll_ms) >= 0) {
            accepted = keycore_presence_step(&presence, picok_board_button_read(), now);
            next_button_poll_ms = now + button_poll_interval_ms;
        }
    }
''')
    # BOOTSEL専用構成は既存のロックアウト付きbutton_taskの実測を利用する。
    replace_once(button, 'void button_task(void) {', '''#if defined(SS44_CONFIG_APPROVAL_SOURCE) && SS44_CONFIG_APPROVAL_SOURCE == 2
extern void keycore_ss44_config_bootsel_sample(uint32_t, bool);
#endif
void button_task(void) {''')
    replace_once(button, '        button_last_poll = now;', '''        button_last_poll = now;
#if defined(SS44_CONFIG_APPROVAL_SOURCE) && SS44_CONFIG_APPROVAL_SOURCE == 2
        keycore_ss44_config_bootsel_sample(now, current_button_state);
        return;
#endif''')
    replace_once(button, '        multicore_lockout_end_timeout_us(1000);', '''#if defined(SS44_CONFIG_APPROVAL_SOURCE) && SS44_CONFIG_APPROVAL_SOURCE == 2
        if (!multicore_lockout_end_timeout_us(1000)) {
            panic("KeyCore BOOTSEL lockout release failed");
        }
#else
        multicore_lockout_end_timeout_us(1000);
#endif''')
    replace_once(button, 'int button_wait(void) {', 'int button_wait(void) {\n    if (req_button_pending) { return 2; }')
    if integrated:
        # 複合版ではUSB接続世代に拘束した共通承認処理を使用する。
        replace_once(button, '#include "presence.h"', '#include "physical_presence_bridge.h"')
        replace_once(button, '    keycore_presence_t presence = {0};\n', '')
        replace_once(button, '    while (!accepted && !cancel_button) {', '''    if (!keycore_presence_begin(start_button, button_timeout)) {
        cancel_button = true;
    }
    while (!accepted && !cancel_button) {''')
        replace_once(button, '            accepted = keycore_presence_step(&presence, picok_board_button_read(), now);', '''            if (cancel_button) { break; }
#if defined(SS44_FIDO_LOCAL_PRESENCE) || defined(KEYCORE_PICO_FIDO_LOCAL_PRESENCE)
            int result = keycore_presence_poll(false, now);
#else
            int result = keycore_presence_poll(picok_board_button_read(), now);
#endif
            accepted = result == 1;
            if (result == 2) { cancel_button = true; }''')
        replace_once(button, '    led_set_mode(led_mode);', '''#if defined(SS44_FIDO_LOCAL_PRESENCE) || defined(KEYCORE_PICO_FIDO_LOCAL_PRESENCE)
    keycore_presence_end_at(timeout ? 1 : cancel_button ? 2 : 0, board_millis());
#else
    keycore_presence_end();
#endif
    led_set_mode(led_mode);''')

    usb = sdk / 'src/usb/usb.c'
    mask = 'PHY_USB_ITF_HID | PHY_USB_ITF_KB' if integrated else 'PHY_USB_ITF_HID'
    if manager_ncm:
        mask += ' | PHY_USB_ITF_LWIP'
    replace_once(usb, '\n#ifdef USB_ITF_HID\n    ITF_HID_TOTAL = 0;', f'\n    enabled_usb_itf = {mask};\n#ifdef USB_ITF_HID\n    ITF_HID_TOTAL = 0;')
    hid = sdk / 'src/usb/hid/hid.c'
    # 上流のOTP等によるキーボード文字列出力を止める。
    replace_once(hid, 'static void send_hid_report(uint8_t report_id) {', 'static void send_hid_report(uint8_t report_id) {\n    (void) report_id;\n    return;')
    cmake = stage / 'CMakeLists.txt'
    with cmake.open('a') as f:
        f.write('\n# KeyCore integration\n')
        f.write('target_include_directories(pico_fido PRIVATE "${KEYCORE_ROOT}/auth")\n')
        if usb_bootsel:
            f.write('if(NOT TARGET pico_usb_reset_interface_headers OR USB_ITF_CCID OR KEYCORE_BOARD_DIR OR KEYCORE_RESERVED_LINKER)\n')
            f.write('    message(FATAL_ERROR "USB BOOTSEL requires a standalone Pico SDK build without CCID or reserved settings flash")\n')
            f.write('endif()\n')
            f.write('target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/auth/usb_bootsel.c")\n')
            f.write('target_link_libraries(pico_fido PRIVATE pico_usb_reset_interface_headers)\n')
        if integrated:
            f.write('target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/auth/usb_generation.cpp")\n')
            f.write('target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/auth/physical_presence_bridge.cpp")\n')
            f.write('add_subdirectory("${KEYCORE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/keycore")\n')
            f.write('if(KEYCORE_BOARD_DIR)\n')
            f.write('    include("${KEYCORE_BOARD_DIR}/keycore-board.cmake")\n')
            f.write('    keycore_board_attach(pico_fido)\n')
            f.write('else()\n')
            f.write('    target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/examples/pico/keyboard.cpp")\n')
            f.write('    if(KEYCORE_PICO_FIDO_LOCAL_PRESENCE)\n')
            f.write('        target_compile_definitions(pico_fido PRIVATE KEYCORE_PICO_FIDO_LOCAL_PRESENCE=1)\n')
            f.write('    endif()\n')
            f.write('    target_link_libraries(pico_fido PRIVATE keycore::debounce keycore::keyboard_hid keycore::mod_tap keycore::layer_tap keycore::configuration)\n')
            f.write('endif()\n')
        f.write('if(KEYCORE_RUNTIME_LINKER)\n')
        f.write('    pico_set_linker_script(pico_fido "${KEYCORE_RUNTIME_LINKER}")\n')
        f.write('    target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/platform/rp2040/runtime_newlib_lock.c")\n')
        f.write('    target_link_options(pico_fido PRIVATE -Wl,--wrap=__malloc_lock,--wrap=__malloc_unlock)\n')
        f.write('elseif(KEYCORE_RESERVED_LINKER)\n')
        f.write('    pico_set_linker_script(pico_fido "${KEYCORE_RESERVED_LINKER}")\n')
        f.write('endif()\n')
    if integrated:
        if not manager_ncm:
            add_configuration_hid(sdk)
        main = sdk / 'src/main.c'
        replace_once(main, 'void execute_tasks(void);', 'extern void keycore_keyboard_task(void);\nvoid execute_tasks(void);')
        replace_once(main, '    tud_task(); // tinyusb device task', '    tud_task(); // tinyusb device task\n    keycore_keyboard_task();')
    if usb_bootsel:
        add_usb_bootsel(sdk)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('source', type=Path)
    parser.add_argument('stage', type=Path)
    parser.add_argument('mode', choices=('minimal','integrated'))
    parser.add_argument('--manager-ncm-preview', action='store_true')
    parser.add_argument('--usb-bootsel', action='store_true')
    args = parser.parse_args()
    prepare(args.source, args.stage, args.mode == 'integrated', args.manager_ncm_preview, args.usb_bootsel)
