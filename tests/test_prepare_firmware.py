import importlib.util
from pathlib import Path
import tempfile
import subprocess
import unittest

spec = importlib.util.spec_from_file_location('prepare', Path(__file__).resolve().parents[1] / 'scripts/prepare-firmware.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class PrepareTest(unittest.TestCase):
    def test_hid_borrowed_buffers(self):
        harness = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define ITF_HID_CTAP 0
#define TYPE_INIT 1
#define FRAME_TYPE(req) ((req)->type)
#define mbedtls_platform_zeroize(p,n) memset((p),0,(n))
static struct { unsigned type; struct{uint8_t data[57];} init; struct{uint8_t data[59];} cont; } frame,*ctap_req=&frame;
static struct { uint16_t len; uint8_t data[301]; } msg_packet;
static struct { uint8_t buffer[1024]; } hid_tx[1];
static bool pending;
bool keycore_apdu_response_pending(void){return pending;}
''' + module.HID_LIFETIME + r'''
int main(void) {
    memset(&frame,1,sizeof(frame));
    frame.type=TYPE_INIT;
    memset(&msg_packet,2,sizeof(msg_packet));
    memset(hid_tx,3,sizeof(hid_tx));
    msg_packet.len=301;
    keycore_hid_input_processed(0);
    assert(!frame.init.data[56] && frame.type==TYPE_INIT && msg_packet.data[300]);
    frame.type=0;
    msg_packet.len=0;
    keycore_hid_input_processed(2);
    keycore_hid_discard_input();
    keycore_hid_output_complete(true,false,0);
    assert(frame.cont.data[58] && msg_packet.data[300] && hid_tx[0].buffer[1023]);
    keycore_hid_owner_returned();
    assert(!frame.cont.data[58] && !msg_packet.data[300]);
    keycore_hid_output_complete(false,false,0);
    keycore_hid_output_complete(true,true,0);
    keycore_hid_output_complete(true,false,59);
    pending=true;
    keycore_hid_output_complete(true,false,0);
    assert(hid_tx[0].buffer[1023]);
    pending=false;
    keycore_hid_output_complete(true,false,0);
    assert(!hid_tx[0].buffer[0] && !hid_tx[0].buffer[1023]);
    msg_packet.len=301;msg_packet.data[300]=7;
    keycore_hid_input_processed(0);msg_packet.len=0;
    keycore_hid_discard_input();assert(!msg_packet.data[300]);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / 'frames.c'
            src.write_text(harness)
            for compiler in ('gcc', 'clang'):
                out = Path(tmp) / compiler
                subprocess.run([compiler, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', str(src), '-o', str(out)], check=True)
                subprocess.run([str(out)], check=True, timeout=5)

    def test_assertion_owner_idle(self):
        # 模擬単調時計と所有スレッドのキュー。実際にステージへ注入するコードを使う。
        harness = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define PICO_PLATFORM 1
#define STATEFUL_WALK_IDLE_MS 30000u
static uint32_t now, timerx, held, waits, blocking, incoming;
static int usb_to_card_q;
static uint8_t sample, *datax, numberOfCredentialsx;
static uint32_t board_millis(void) { return now; }
static void reset_gna_state(void) { ++held; datax=NULL; numberOfCredentialsx=0; }
static void sleep_ms(unsigned n) { now+=n; ++waits; assert(waits<4); }
static bool queue_try_remove(int *q, uint32_t *m) { (void)q; *m=incoming; return incoming!=0; }
static void queue_remove_blocking(int *q, uint32_t *m) { (void)q; ++blocking; *m=10; }
''' + module.ASSERTION_EXPIRY + module.ASSERTION_WAIT + r'''
int main(void) {
    assert(keycore_cbor_wait()==10 && !waits && !held);
    timerx=UINT32_MAX-10; now=timerx+29999u; datax=&sample; numberOfCredentialsx=2;
    incoming=42; assert(keycore_cbor_wait()==42 && !waits && !held && datax);
    incoming=0; assert(keycore_cbor_wait()==10 && waits==1 && held==1 && !datax);
    assert(keycore_cbor_wait()==10 && waits==1 && held==1 && blocking==3);
    timerx=0; now=30000; datax=&sample; incoming=7;
    assert(!keycore_assertion_pending() && held==2 && !datax);
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / 'owner.c'
            src.write_text(harness)
            for compiler in ('gcc', 'clang'):
                out = Path(tmp) / compiler
                subprocess.run([compiler, '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror', str(src), '-o', str(out)], check=True)
                subprocess.run([str(out)], check=True, timeout=5)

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
            files['src/fido/cbor_get_assertion.c'] += 'int cbor_get_next_assertion(const uint8_t *data, size_t len) {\n}\n'
            files['src/fido/cbor.c'] = '''void *cbor_thread(void *arg);
        uint32_t m;
        queue_remove_blocking(&usb_to_card_q, &m);
        uint32_t flag = m + 1;
        queue_add_blocking(&card_to_usb_q, &flag);
'''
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
            files['pico-keys-sdk/src/apdu.c'] = 'static bool response_pending = false;\n'
            files['pico-keys-sdk/src/usb/hid/hid.c'] += '''CTAPHID_FRAME *ctap_req = NULL, *ctap_resp = NULL;
            memcpy(&last_req, ctap_req, sizeof(CTAPHID_FRAME));
                memcpy(&last_req, ctap_req, sizeof(CTAPHID_FRAME));
            int proc_pkt = driver_process_usb_packet_hid(bufsize);
        ctap_error(CTAP1_ERR_MSG_TIMEOUT);
        last_packet_time = 0;
        msg_packet.len = msg_packet.current_len = 0;
            driver_exec_finished_hid(finished_data_size);
        CTAPHID_FRAME *req = (CTAPHID_FRAME *) report;
        if (hid_tx[ITF_HID_CTAP].r_ptr >= hid_tx[ITF_HID_CTAP].w_ptr) {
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
                self.assertIn(module.ASSERTION_EXPIRY, assertion)
                cbor = (stage / 'src/fido/cbor.c').read_text()
                self.assertIn(module.ASSERTION_WAIT, cbor)
                self.assertLess(cbor.index('reset_gna_state();'), cbor.index('queue_add_blocking('))
                hid = (stage / 'pico-keys-sdk/src/usb/hid/hid.c').read_text()
                self.assertIn(module.HID_LIFETIME, hid)
                self.assertNotIn('memcpy(&last_req,', hid)
                self.assertEqual(hid.count('last_req.cid = ctap_req->cid;'), 2)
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
