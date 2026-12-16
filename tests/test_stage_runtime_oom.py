import importlib.util
from pathlib import Path
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location('oom', Path(__file__).resolve().parents[1] / 'scripts/stage-runtime-oom.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class StageRuntimeOomTest(unittest.TestCase):
	def fixture(self, root, mask=None, config=False):
		if mask is None:
			mask = next(iter(MODULE.USB_MASKS))
		usb = mask + '\n'
		if config:
			usb += '    ITF_HID_CONFIG = ITF_HID_TOTAL++;\n    ITF_CONFIG = ITF_TOTAL++;\n'
		patches = {**MODULE.PATCHES, **MODULE.usb_patches(usb)}
		files = {name: '\n\n'.join(old for old, _ in replacements) for name, replacements in patches.items()}
		files[MODULE.USB] += '\n' + usb
		for name, text in files.items():
			path = root / name
			path.parent.mkdir(parents=True, exist_ok=True)
			path.write_text(text, encoding='utf-8')
		return files

	def test_hooks(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			self.fixture(root)
			MODULE.stage(root)
			for name, replacements in MODULE.PATCHES.items():
				text = (root / name).read_text(encoding='utf-8')
				for _, new in replacements:
					self.assertEqual(text.count(new), 1)
			with self.assertRaises(ValueError):
				MODULE.stage(root)

	def test_recoverable_sites_only(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			for name, sites in MODULE.RECOVERABLE_CALLOC.items():
				path = root/name
				path.parent.mkdir(parents=True, exist_ok=True)
				path.write_text('#include "picokeys.h"\n'+'\n'.join(sites)+'\nother_calloc(1,1);\n')
			outputs = {}
			MODULE.bind_recoverable(root, outputs)
			for name, sites in MODULE.RECOVERABLE_CALLOC.items():
				text = outputs[root/name]
				self.assertIn('other_calloc(1,1);', text)
				self.assertEqual(text.count('keycore_runtime_try_calloc('),len(sites)+1)
				for call in sites:
					self.assertIn(call.replace('calloc(', 'keycore_runtime_try_calloc('),text)
					self.assertNotIn(call,text)
			with self.assertRaises(ValueError):
				MODULE.bind_recoverable(root, outputs)

	def test_bad_recovery_site_no_partial_changes(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			files = self.fixture(root)
			with self.assertRaises(ValueError):
				MODULE.stage(root,recoverable=True)
			for name, text in files.items():
				self.assertEqual((root/name).read_text(),text)

	def test_host_keeps_usb(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			files = self.fixture(root)
			MODULE.stage(root, static_usb=False)
			for name in (MODULE.USB, MODULE.HID):
				self.assertEqual((root / name).read_text(encoding='utf-8'), files[name])
			for name, replacements in MODULE.PATCHES.items():
				text = (root / name).read_text(encoding='utf-8')
				for _, new in replacements:
					self.assertEqual(text.count(new), 1)

	def test_entropy_config_reset(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			self.fixture(root)
			path = root/'src/fido/cbor_config.c'
			old, alternate, expected = MODULE.ENTROPY_CONFIG_RESET
			text = path.read_text(encoding='utf-8').replace(old, alternate)
			path.write_text(text, encoding='utf-8')
			MODULE.stage(root, static_usb=False)
			text = path.read_text(encoding='utf-8')
			self.assertIn(expected, text)
			self.assertLess(text.index('uint8_t *dataf ='), text.index(expected))

	def test_static_usb_counts(self):
		for mask, hid, total, config in ((list(MODULE.USB_MASKS)[0], 1, 1, False), (list(MODULE.USB_MASKS)[1], 3, 3, True), (list(MODULE.USB_MASKS)[2], 2, 3, False)):
			with self.subTest(mask=mask), tempfile.TemporaryDirectory() as tmp:
				root = Path(tmp)
				self.fixture(root, mask, config)
				MODULE.stage(root)
				usb = (root / MODULE.USB).read_text(encoding='utf-8')
				hid_text = (root / MODULE.HID).read_text(encoding='utf-8')
				self.assertIn(f'timeout_counter[{total}]', usb)
				self.assertIn(f'hid_rx[{hid}], hid_tx[{hid}]', hid_text)
				self.assertNotIn('calloc(', usb + hid_text)

	def test_usb_configuration_mismatch(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			files = self.fixture(root)
			files[MODULE.USB] += list(MODULE.USB_MASKS)[2] + '\n'
			(root / MODULE.USB).write_text(files[MODULE.USB], encoding='utf-8')
			with self.assertRaises(ValueError):
				MODULE.stage(root)
			for path, text in files.items():
				self.assertEqual((root / path).read_text(encoding='utf-8'), text)

	def test_mismatch_no_partial_changes(self):
		for name, replacements in MODULE.PATCHES.items():
			for old, _ in replacements:
				for replacement in ('unexpected', old + '\n' + old):
					with tempfile.TemporaryDirectory() as tmp:
						root = Path(tmp)
						files = self.fixture(root)
						files[name] = files[name].replace(old, replacement, 1)
						(root / name).write_text(files[name], encoding='utf-8')
						with self.assertRaises(ValueError):
							MODULE.stage(root)
						for path, text in files.items():
							self.assertEqual((root / path).read_text(encoding='utf-8'), text)


if __name__ == '__main__':
	unittest.main()
