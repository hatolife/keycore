#!/usr/bin/env python3
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('stage',Path(__file__).resolve().parents[1]/'scripts/stage-oath-keyboard-endpoint.py')
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
# 固定版記述子の列挙と既存ステージの設定HID追加を再現する。
DESC = '''#include <stdint.h>
#define TUSB_DIR_IN_MASK 0x80
#define TUD_HID_DESCRIPTOR(a,b,c,d,ep,size,interval) ep
#define ITF_KEYBOARD 1
#define HID_ITF_PROTOCOL_NONE 0
static const uint8_t desc_hid_report_kb[] = { 0 };
enum
{
    EPNUM_DUMMY = 0,
#ifdef USB_ITF_CCID
    EPNUM_CCID,
#if TUSB_SMARTCARD_CCID_EPS == 3
    EPNUM_CCID_INT,
#endif
    EPNUM_WCID,
#endif
#ifdef USB_ITF_HID
    EPNUM_HID,
    EPNUM_HID_KB,
    EPNUM_HID_CONFIG,
#endif
#ifdef USB_ITF_LWIP
    EPNUM_LWIP_NOTIF,
    EPNUM_LWIP,
#endif
    EPNUM_TOTAL
};
int main(void) {
        (void)desc_hid_report_kb;
#ifdef USB_ITF_HID
        const uint8_t desc_kb[] = { TUD_HID_DESCRIPTOR(ITF_KEYBOARD, ITF_KEYBOARD + 6, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_report_kb), (uint8_t)TUSB_DIR_IN_MASK | EPNUM_HID_KB, 16, 5) };
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
        return keycore_oath_keyboard_endpoint() != desc_kb[0];
#else
        return desc_kb[0] == 0;
#endif
#else
        (void)desc_hid_report_kb;
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
        return keycore_oath_keyboard_endpoint() != 0;
#else
        return 0;
#endif
#endif
}
'''

class StageTest(unittest.TestCase):
	def fixture(self,root,text=DESC):
		path=root/'pico-keys-sdk/src/usb/usb_descriptors.c'; path.parent.mkdir(parents=True); path.write_text(text,encoding='utf-8'); return path

	def test_variants(self):
		with tempfile.TemporaryDirectory() as directory:
			root=Path(directory); path=self.fixture(root); mod.stage(root); staged=path.read_text(encoding='utf-8')
			self.assertIn('(uint8_t)TUSB_DIR_IN_MASK | EPNUM_HID_KB, 16, 5',staged)
			for compiler in ('gcc','clang'):
				for mode in ([],['-DUSB_ITF_HID'],['-DUSB_ITF_HID','-DUSB_ITF_CCID','-DTUSB_SMARTCARD_CCID_EPS=3','-DUSB_ITF_LWIP']):
					for enabled in (0,1):
						binary=root/'test'
						subprocess.run([compiler,'-std=c11','-Wall','-Wextra','-Werror','-pedantic',f'-DKEYCORE_OATH_HID={enabled}',*mode,str(path),'-o',str(binary)],check=True)
						subprocess.run([str(binary)],check=True)
						symbols=subprocess.check_output(['nm',str(binary)],text=True)
						self.assertEqual('keycore_oath_keyboard_endpoint' in symbols,bool(enabled))
			with self.assertRaises(ValueError): mod.stage(root)
			self.assertEqual(path.read_text(encoding='utf-8'),staged)

	def test_fail_closed(self):
		for invalid in (DESC.replace('    EPNUM_HID_KB,','    EPNUM_OTHER,'),DESC.replace('    EPNUM_TOTAL','    EPNUM_OTHER'),DESC.replace('| EPNUM_HID_KB,','| EPNUM_HID_CONFIG,'),DESC):
			with tempfile.TemporaryDirectory() as directory:
				root=Path(directory); path=self.fixture(root,invalid)
				if invalid==DESC: (root/'pico-keys-sdk/.git').mkdir()
				with self.assertRaises(ValueError): mod.stage(root)
				self.assertEqual(path.read_text(encoding='utf-8'),invalid)

if __name__ == '__main__':
	unittest.main()
