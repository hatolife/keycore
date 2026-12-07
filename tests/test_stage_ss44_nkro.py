#!/usr/bin/env python3
import importlib.util
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('stage',Path(__file__).resolve().parents[1]/'scripts/stage-ss44-nkro.py')
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
DESC = '''uint8_t const desc_hid_report_kb[] = {
    TUD_HID_REPORT_DESC_KEYBOARD(HID_USAGE_PAGE(HID_USAGE_DESKTOP_KEYBOARD), HID_FEATURE( HID_DATA | HID_VARIABLE | HID_ABSOLUTE),)
};
        const uint8_t desc_kb[] = { TUD_HID_DESCRIPTOR(ITF_KEYBOARD, ITF_KEYBOARD + 6, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_report_kb), (uint8_t)TUSB_DIR_IN_MASK | EPNUM_HID_KB, 16, 5) };
'''
HID = '''uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) {
    if (itf == ITF_HID_CONFIG) { return keycore_config_get(buffer, reqlen); }
}
'''

class StageTest(unittest.TestCase):
	def fixture(self,root):
		desc=root/'pico-keys-sdk/src/usb/usb_descriptors.c'
		hid=desc.parent/'hid/hid.c'
		hid.parent.mkdir(parents=True)
		desc.write_text(DESC); hid.write_text(HID)
		return desc,hid

	def test_keyboard_only(self):
		with tempfile.TemporaryDirectory() as directory:
			root=Path(directory); desc,hid=self.fixture(root)
			mod.stage(root); d,h=desc.read_text(),hid.read_text()
			self.assertIn('KEYCORE_NKRO_REPORT_DESCRIPTOR',d)
			self.assertIn('HID_ITF_PROTOCOL_KEYBOARD, sizeof(desc_hid_report_kb)',d)
			self.assertIn('EPNUM_HID_KB, 32, 5',d)
			self.assertIn(DESC.splitlines()[3],d)
			self.assertIn('if (itf == ITF_HID_KB)',h)
			self.assertIn('if (itf == ITF_HID_CONFIG)',h)
			with self.assertRaises(ValueError): mod.stage(root)
			self.assertEqual((d,h),(desc.read_text(),hid.read_text()))

	def test_fail_closed(self):
		for checkout in (True,False):
			with tempfile.TemporaryDirectory() as directory:
				root=Path(directory); desc,hid=self.fixture(root)
				if checkout: (root/'.git').mkdir()
				else: hid.write_text('invalid')
				before=desc.read_text(),hid.read_text()
				with self.assertRaises(ValueError): mod.stage(root)
				self.assertEqual(before,(desc.read_text(),hid.read_text()))

if __name__ == '__main__':
	unittest.main()
