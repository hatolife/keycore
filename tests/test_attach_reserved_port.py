import importlib.util
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

SCRIPT_ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('attach', Path(__file__).resolve().parents[1] / 'scripts/attach-reserved-port.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


@unittest.skipUnless(os.environ.get('PICO_FIDO_DIR'), 'pinned Pico Fido source required')
class AttachmentTest(unittest.TestCase):
	def setUp(self):
		self.temp = tempfile.TemporaryDirectory()
		self.addCleanup(self.temp.cleanup)
		self.stage = Path(self.temp.name)
		source = Path(os.environ['PICO_FIDO_DIR']) / 'pico-keys-sdk'
		self.low = self.stage / 'pico-keys-sdk/src/fs/low_flash.c'
		self.usb = self.stage / 'pico-keys-sdk/src/usb/usb.c'
		self.cmake = self.stage / 'CMakeLists.txt'
		self.main = self.stage / 'pico-keys-sdk/src/main.c'
		self.low.parent.mkdir(parents=True)
		self.usb.parent.mkdir(parents=True)
		shutil.copyfile(source / 'src/fs/low_flash.c', self.low)
		self.usb.write_text((source / 'src/usb/usb.c').read_text().replace('uint8_t ITF_HID_TOTAL = 0;', 'uint8_t ITF_HID_TOTAL = 0;\n    uint8_t ITF_HID_CONFIG = ITF_INVALID, ITF_CONFIG = ITF_INVALID;'), encoding='utf-8')
		self.main.write_text((source / 'src/main.c').read_text().replace('    tud_task(); // tinyusb device task','    tud_task(); // tinyusb device task\n    keycore_keyboard_task();'), encoding='utf-8')
		self.cmake.write_text('# KeyCore integration\nif(KEYCORE_RESERVED_LINKER)\nendif()\n', encoding='utf-8')

	def snapshot(self):
		return tuple(p.read_bytes() for p in (self.low,self.usb,self.cmake,self.main))

	def test_attach(self):
		MODULE.attach(self.stage)
		self.assertIn('#include "flash/reserved_port.inc"', self.low.read_text())
		self.assertIn('keycore_flash_peer_available', self.usb.read_text())
		self.assertIn('NOT PICO_BOARD STREQUAL "pico"', self.cmake.read_text())
		entry = self.main.read_text()
		self.assertLess(entry.index('low_flash_init();'), entry.index('keycore_flash_boot_restore(keycore_restore_at_boot)'))
		self.assertLess(entry.index('keycore_flash_boot_restore(keycore_restore_at_boot)'), entry.index('usb_init();'))
		before = self.snapshot()
		with self.assertRaises(ValueError):
			MODULE.attach(self.stage)
		self.assertEqual(before, self.snapshot())

	def test_ss44_restore(self):
		MODULE.attach(self.stage, ss44_restore=True)
		cmake = self.cmake.read_text()
		self.assertIn('NOT KEYCORE_EXTERNAL_RAM_CONFIG', cmake)
		self.assertIn('NOT KEYCORE_SPLIT_RAW_EVIDENCE', cmake)
		self.assertIn('NOT PICO_BOARD STREQUAL "waveshare_rp2040_zero"', cmake)
		self.assertIn('OR KEYCORE_EXPERIMENTAL_USB_COMPLETION OR KEYCORE_EXPERIMENTAL_SAVE_WRITE)', cmake)
		self.assertIn('keycore_flash_boot_restore(keycore_restore_at_boot)', self.main.read_text())
		self.assertIn('#include "flash/reserved_port.inc"', self.low.read_text())

	def test_ss44_ncm_restore(self):
		self.usb.write_text(self.usb.read_text().replace('    uint8_t ITF_HID_CONFIG = ITF_INVALID, ITF_CONFIG = ITF_INVALID;', ''))
		self.cmake.write_text(self.cmake.read_text()+'# SS44 Manager NCM evaluation\n')
		before = self.snapshot()
		with self.assertRaises(ValueError):
			MODULE.attach(self.stage, manager_ncm=True)
		self.assertEqual(before,self.snapshot())
		MODULE.attach(self.stage, ss44_restore=True, manager_ncm=True)
		self.assertIn('keycore_flash_boot_restore(keycore_restore_at_boot)', self.main.read_text())
		self.assertIn('#include "flash/reserved_port.inc"', self.low.read_text())

	@unittest.skipUnless(shutil.which('gcc') and shutil.which('clang'), 'GCC and Clang required')
	def test_peer_prototype(self):
		# 上流に追加した実コードを抜き出し、ARM生成と同じプロトタイプ警告を検査する。
		original = self.usb.read_text()
		MODULE.attach(self.stage)
		suffix = self.usb.read_text()[len(original):]
		stub = '''#include <stdbool.h>
#include <stddef.h>
static void *(*card_locked_func)(void *) = NULL;
static bool is_busy(void){ return false; }
static int usb_to_card_q, card_to_usb_q;
static bool queue_is_empty(int *q){ return *q == 0; }
'''
		path = self.stage / 'peer.c'
		path.write_text(stub+suffix, encoding='utf-8')
		for compiler in ('gcc','clang'):
			with self.subTest(compiler=compiler):
				subprocess.run([compiler,'-std=c11','-Wall','-Wextra','-Werror','-Wmissing-prototypes','-DPICO_RP2040=1','-DKEYCORE_RESERVED_FLASH_PORT=1','-I'+str(SCRIPT_ROOT/'keycore'/'auth'),'-fsyntax-only',str(path)], check=True)

	def test_invalid(self):
		self.low.write_bytes(self.low.read_bytes()+b'\n')
		before = self.snapshot()
		with self.assertRaises(ValueError):
			MODULE.attach(self.stage)
		self.assertEqual(before, self.snapshot())

	def test_checkout(self):
		(self.stage / '.git').mkdir()
		before = self.snapshot()
		with self.assertRaises(ValueError):
			MODULE.attach(self.stage)
		self.assertEqual(before, self.snapshot())


if __name__ == '__main__':
	unittest.main()
