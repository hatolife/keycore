#!/usr/bin/env python3
import importlib.util
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('stage',Path(__file__).resolve().parents[1]/'scripts/stage-ss44-unified.py')
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
FIXTURE = '''extern int rescue_migrate_keydev(void);
int main(void) {
    serial_init();
    board_init();
    stdio_init_all();
    random_init();
    low_flash_init();
    usb_init();
}
'''

class StageTest(unittest.TestCase):
	def fixture(self,root,content=FIXTURE):
		path = root/'pico-keys-sdk/src/main.c'
		path.parent.mkdir(parents=True)
		path.write_text(content)
		return path

	def test_role_before_master_initialization(self):
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			path = self.fixture(root)
			mod.stage(root)
			result = path.read_text()
			self.assertIn('#ifdef KEYCORE_SS44_UNIFIED',result)
			self.assertLess(result.index('extern void keycore_ss44_boot_role(void);'),result.index('int main(void)'))
			self.assertLess(result.index('keycore_ss44_boot_role();'),result.index('random_init();'))
			self.assertLess(result.index('keycore_ss44_boot_role();'),result.index('low_flash_init();'))
			self.assertLess(result.index('keycore_ss44_boot_role();'),result.index('usb_init();'))
			with self.assertRaises(ValueError):
				mod.stage(root)
			self.assertEqual(path.read_text(),result)

	def test_refuse_checkout_or_invalid_anchor(self):
		for checkout in (True,False):
			with tempfile.TemporaryDirectory() as directory:
				root = Path(directory)
				content = FIXTURE if checkout else FIXTURE.replace('board_init();','unknown();')
				path = self.fixture(root,content)
				if checkout:
					(root/'.git').mkdir()
				with self.assertRaises(ValueError):
					mod.stage(root)
				self.assertEqual(path.read_text(),content)

if __name__ == '__main__':
	unittest.main()
