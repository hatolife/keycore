import importlib.util
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('prepare', Path(__file__).resolve().parents[1] / 'scripts/prepare-firmware.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class PrepareTest(unittest.TestCase):
    def test_modes(self):
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp) / 'upstream'
            files = {
                'CMakeLists.txt': 'project(pico_fido)\n',
                'pico-keys-sdk/src/button.c': '''#include "button.h"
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
                'pico-keys-sdk/src/usb/usb.c': '\n#ifdef USB_ITF_HID\n    ITF_HID_TOTAL = 0;\n',
                'pico-keys-sdk/src/usb/hid/hid.c': 'static void send_hid_report(uint8_t report_id) {\n}\n',
                'pico-keys-sdk/src/main.c': 'void execute_tasks(void);\n    tud_task(); // tinyusb device task\n',
            }
            for name, value in files.items():
                path = source / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(value)
            for integrated in (False, True):
                stage = Path(tmp) / str(integrated)
                module.prepare(source, stage, integrated)
                button = (stage / 'pico-keys-sdk/src/button.c').read_text()
                self.assertNotIn('!force_button_wait', button)
                self.assertIn('keycore_presence_step', button)
                self.assertIn('req_button_pending', button)
                usb = (stage / 'pico-keys-sdk/src/usb/usb.c').read_text()
                self.assertEqual('PHY_USB_ITF_KB' in usb, integrated)
                main = (stage / 'pico-keys-sdk/src/main.c').read_text()
                self.assertEqual('keycore_keyboard_task();' in main, integrated)
                cmake = (stage / 'CMakeLists.txt').read_text()
                self.assertEqual('keycore::keyboard_hid' in cmake, integrated)
            for name, value in files.items():
                self.assertEqual((source / name).read_text(), value)
            with self.assertRaises(FileExistsError):
                module.prepare(source, Path(tmp) / 'True', True)
            (source / 'pico-keys-sdk/src/button.c').write_text('different source')
            with self.assertRaises(RuntimeError):
                module.prepare(source, Path(tmp) / 'bad', True)


if __name__ == '__main__':
    unittest.main()
