import importlib.util
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('prepare', Path(__file__).resolve().parents[1] / 'scripts/prepare-firmware.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class PrepareTest(unittest.TestCase):
    def test_usb_bootsel_control_transfer(self):
        root = Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as tmp:
            binary = Path(tmp) / 'usb_bootsel'
            subprocess.run(shlex.split(os.environ.get('CC', 'cc')) + [
                '-std=c99', '-Wall', '-Wextra', '-Werror', '-Wmissing-prototypes', '-I', 'tests/fake_bootsel',
                '-I', 'keycore/auth', 'tests/usb_bootsel.c', 'keycore/auth/usb_bootsel.c', '-o', str(binary),
            ], cwd=root, check=True)
            subprocess.run([str(binary)], check=True)

    def test_modes(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / 'upstream'
            files = {
                'CMakeLists.txt': 'project(pico_fido)\n',
                'src/fido/cbor_client_pin.c': '''#include "object_authorization.h"
int cbor_client_pin(const uint8_t *data, size_t len) {
    if (error) { goto err; }
    uint8_t keydev[32] = {0};
    uint8_t hmac[32];
    uint8_t hmac[32];
    uint8_t buf[32];
    uint8_t t[32];
        uint8_t sharedSecret[64];
        uint8_t sharedSecret[64];
        uint8_t sharedSecret[64];
        uint8_t paddedNewPin[256 + IV_SIZE] = { 0 };
        uint8_t paddedNewPin[256 + IV_SIZE] = { 0 };
        uint8_t hsh[35], dhash[32];
        uint8_t pin_data[PIN_DATA_LEN];
        uint8_t pin_data[PIN_DATA_LEN];
        uint8_t dhash[32], off = 3;
        uint8_t dhash[32], off = 3;
        uint8_t paddedNewPin[64], poff = 0;
err:
    return 0;
}
''',
                'pico-keys-sdk/src/button.c': '''#include "button.h"
void button_task(void) {
        multicore_lockout_end_timeout_us(1000);
        button_last_poll = now;
}
int button_wait(void) {
    if (button_timeout == 0 && !force_button_wait) {
        signal_emit(SIGNAL_USER_PRESENCE_COMPLETED);
        return 0;
    }
    bool button_pressed = picok_board_button_read();
    while (button_pressed == false && cancel_button == false) {
        execute_tasks();
    }
    led_set_mode(led_mode);
}
''',
                'pico-keys-sdk/src/usb/usb.c': 'uint8_t ITF_HID_TOTAL = 0;\n#ifdef USB_ITF_HID\n    ITF_HID_TOTAL = 0;\n#endif\n#ifdef USB_ITF_CCID\n    if (enabled_usb_itf & PHY_USB_ITF_CCID) {\n',
                'pico-keys-sdk/src/usb/usb.h': 'extern uint8_t ITF_HID_TOTAL;',
                'pico-keys-sdk/src/usb/tusb_config.h': '#define CFG_TUD_HID               2',
                'pico-keys-sdk/src/usb/usb_descriptors.c': '#if defined(PICO_PLATFORM) || defined(ESP_PLATFORM)\n#define USB_BCD   0x0210\n#else\n#define USB_BCD   0x0110\n#endif\n+ TUD_HID_INOUT_DESC_LEN + TUD_HID_DESC_LEN\n    EPNUM_HID_KB,\nuint8_t const desc_hid_report_kb[] = {\n        return desc_hid_report_kb;\n    }\n        p += sizeof(desc_kb);\n    }',
                'pico-keys-sdk/src/usb/hid/hid.c': 'static void send_hid_report(uint8_t report_id) {\n}\nuint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) {\n}\nvoid tud_hid_set_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t const *buffer, uint16_t bufsize) {\n}\n',
                'pico-keys-sdk/src/main.c': 'void execute_tasks(void);\n    tud_task(); // tinyusb device task\n',
            }
            for filename, signature in (
                ('cbor_make_credential.c', 'int cbor_make_credential(const uint8_t *data, size_t len) {'),
                ('cbor_get_assertion.c', 'int cbor_get_assertion(const uint8_t *data, size_t len, bool next) {'),
            ):
                files['src/fido/' + filename] = '#include "crypto_utils.h"\n' + signature + '\n' + '''    if (error) { goto err; }
    uint8_t largeBlobKey[32] = {0};
    uint8_t *aut_data = NULL;
    aut_data = (uint8_t *) calloc(1, aut_data_len + clientDataHash.len);
    {
        uint8_t sharedSecret[64] = {0};
        uint8_t salt_dec[64] = {0};
        uint8_t cred_random[64] = {0}, *crd = NULL;
        uint8_t out1[64] = {0}, hmac_res[80] = {0};
    }
'''
                if filename == 'cbor_make_credential.c':
                    files['src/fido/' + filename] += '    { uint8_t key[32] = {0}; }\n        CBOR_FREE_BYTE_STRING(extensions.credBlob);\n'
                else:
                    files['src/fido/' + filename] += '    uint8_t ext[512] = {0};\n    if (datax) {\n        free(datax);\n    }\n'
                files['src/fido/' + filename] += 'err:\n    if (aut_data) {\n        free(aut_data);\n    }\n    return 0;\n}\n'
            files['src/fido/fido.c'] = '''#include "crypto_utils.h"
    uint8_t hmac[32], d[32];
    uint8_t outk[67] = { 0 };
    uint8_t cert[2048], outk[32];
            uint8_t t[32];
            uint8_t t[32];
'''
            files['src/fido/vault.c'] = '''#include "vault.h"
        uint8_t kvault[VAULT_KEY_BYTES] = {0};
        uint8_t kvault[VAULT_KEY_BYTES] = {0};
'''
            files['src/fido/credential.c'] = '            CBOR_FREE_BYTE_STRING(cred->extensions.credBlob);\n'
            files['pico-keys-sdk/src/usb/hid/hid.c'] += '''    CTAPHID_FRAME *resp = (CTAPHID_FRAME *) (hid_tx[ITF_HID_CTAP].buffer + sizeof(hid_tx[ITF_HID_CTAP].buffer) - 64);
    //memset(ctap_resp, 0, sizeof(CTAPHID_FRAME));
'''
            for name, value in files.items():
                path = source / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(value)
            for integrated in (False, True):
                stage = Path(tmp) / str(integrated)
                module.prepare(source, stage, integrated)
                pin = (stage / 'src/fido/cbor_client_pin.c').read_text()
                self.assertIn('#include "pin_secret_cleanup.h"', pin)
                self.assertEqual(pin.count('KEYCORE_PIN_WIPE('), 17)
                self.assertLess(pin.index('keydev[32]'), pin.index('goto err;'))
                for filename, count in (('cbor_make_credential.c', 6), ('cbor_get_assertion.c', 6), ('fido.c', 5), ('vault.c', 2)):
                    text = (stage / 'src/fido' / filename).read_text()
                    self.assertEqual(text.count('KEYCORE_PIN_WIPE('), count)
                    if filename.startswith('cbor_'):
                        self.assertLess(text.index('largeBlobKey[32]'), text.index('goto err;'))
                        self.assertIn('mbedtls_platform_zeroize(aut_data, aut_data_size);', text)
                        self.assertIn('if (!aut_data)', text)
                assertion = (stage / 'src/fido/cbor_get_assertion.c').read_text()
                self.assertIn('mbedtls_platform_zeroize(datax, lenx);', assertion)
                credential = (stage / 'src/fido/credential.c').read_text()
                self.assertIn('!cred->extensions.credBlob.nofree', credential)
                button = (stage / 'pico-keys-sdk/src/button.c').read_text()
                self.assertNotIn('!force_button_wait', button)
                self.assertEqual('keycore_presence_step' in button, not integrated)
                self.assertEqual('keycore_presence_begin' in button, integrated)
                self.assertEqual('keycore_presence_poll' in button, integrated)
                self.assertEqual('keycore_presence_end' in button, integrated)
                self.assertIn('req_button_pending', button)
                self.assertIn('keycore_ss44_config_bootsel_sample(now, current_button_state);', button)
                usb = (stage / 'pico-keys-sdk/src/usb/usb.c').read_text()
                self.assertEqual('PHY_USB_ITF_KB' in usb, integrated)
                main = (stage / 'pico-keys-sdk/src/main.c').read_text()
                self.assertEqual('keycore_keyboard_task();' in main, integrated)
                cmake = (stage / 'CMakeLists.txt').read_text()
                self.assertIn('if(KEYCORE_RUNTIME_LINKER)\n    pico_set_linker_script(pico_fido "${KEYCORE_RUNTIME_LINKER}")\n    target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/platform/rp2040/runtime_newlib_lock.c")\n    target_link_options(pico_fido PRIVATE -Wl,--wrap=__malloc_lock,--wrap=__malloc_unlock)\nelseif(KEYCORE_RESERVED_LINKER)', cmake)
                self.assertEqual('keycore::keyboard_hid' in cmake, integrated)
                self.assertEqual('auth/usb_generation.cpp' in cmake, integrated)
                self.assertEqual('auth/physical_presence_bridge.cpp' in cmake, integrated)
                self.assertEqual('KEYCORE_PICO_FIDO_LOCAL_PRESENCE=1' in cmake, integrated)
                self.assertEqual('defined(KEYCORE_PICO_FIDO_LOCAL_PRESENCE)' in button, integrated)
                self.assertEqual('ITF_HID_CONFIG' in usb, integrated)
                hid = (stage / 'pico-keys-sdk/src/usb/hid/hid.c').read_text()
                self.assertEqual('keycore_config_set' in hid, integrated)
                self.assertIn('CTAPHID_FRAME frame = {0};', hid)
                desc = (stage / 'pico-keys-sdk/src/usb/usb_descriptors.c').read_text()
                self.assertEqual('desc_hid_report_config' in desc, integrated)
                self.assertIn('#if defined(PICO_PLATFORM) || defined(ESP_PLATFORM)\n#ifdef USB_ITF_WCID\n#define USB_BCD   0x0210\n#else\n#define USB_BCD   0x0200\n#endif\n#else\n#define USB_BCD   0x0110\n#endif', desc)
            for name, value in files.items():
                self.assertEqual((source / name).read_text(), value)
            with self.assertRaises(FileExistsError):
                module.prepare(source, Path(tmp) / 'True', True)
            (source / 'pico-keys-sdk/src/button.c').write_text('different source')
            with self.assertRaises(RuntimeError):
                module.prepare(source, Path(tmp) / 'bad', True)


if __name__ == '__main__':
    unittest.main()
