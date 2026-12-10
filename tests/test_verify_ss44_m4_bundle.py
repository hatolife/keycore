import importlib
import io
import json
from pathlib import Path
import struct
import sys
import unittest
import warnings
import zipfile

from test_elf_size import image_with_symbols
from test_firmware_size import block

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
verify = importlib.import_module('verify-ss44-m4-bundle')
flash = importlib.import_module('firmware-size')
elf_size = importlib.import_module('elf-size')
history = importlib.import_module('reserve-keymap-flash')
def add_load_image(elf):
	# A short file-backed segment and padding occupy one UF2 page.
	phoff = len(elf)
	struct.pack_into('<I', elf, 28, phoff)
	struct.pack_into('<HH', elf, 42, 32, 1)
	elf += struct.pack('<8I', 1, phoff + 32, 0x20000000, flash.BASE, 3, 3, 4, 1)
	elf += bytes((11, 22, 33))
	return elf


GENERATION = '1' * 40


class BundleTest(unittest.TestCase):
	def setUp(self):
		values = dict(zip(elf_size.LINKER_SYMBOLS, (0x20000040, 0x2003c000, 0x20040000,
			0x20042000, 0x2003c000, 0x20040000)))
		elf = image_with_symbols(values)
		shoff, = struct.unpack_from("<I", elf, 32)
		struct.pack_into("<I", elf, shoff+40*4+12, 0x2003c000)
		struct.pack_into("<I", elf, shoff+40*4+20, 16384)
		struct.pack_into("<I", elf, shoff+40*6+20, 0)
		elf = add_load_image(elf)
		uf2 = block(flash.BASE)
		uf2[32:35] = bytes((11, 22, 33))
		self.members = {
			'SHA256SUMS': f'{verify.sha256(uf2)}  pico_fido.uf2\n',
			'keycore-commit.txt': GENERATION + '\n',
			'pico_fido.uf2': uf2, 'firmware.elf': elf,
			'history48-manifest.json': json.dumps(history.history48_manifest(uf2, compact=True)),
			'size.json': json.dumps(flash.measure(uf2, 'history48')),
			'elf-size.json': json.dumps(elf_size.measure(elf)),
		}

	def zip(self, duplicate=None):
		data = io.BytesIO()
		with zipfile.ZipFile(data, 'w') as archive:
			for name, contents in self.members.items():
				archive.writestr(name, contents)
			if duplicate:
				with warnings.catch_warnings():
					warnings.simplefilter('ignore', UserWarning)
					archive.writestr(duplicate, 'duplicate')
		return data.getvalue()

	def verify(self, data=None, digest=None, generation=GENERATION):
		data = self.zip() if data is None else data
		return verify.verify(data, digest or verify.sha256(data), generation)

	def test_success(self):
		report = self.verify()
		self.assertEqual(report['history48_blocks'], 1)
		self.assertEqual(report['elf_sha256'], verify.sha256(self.members['firmware.elf']))
		self.assertEqual((report['core0_reserved_bytes'], report['core1_reserved_bytes']), (8192, 16384))

	def test_trusted_inputs(self):
		with self.assertRaisesRegex(ValueError, 'ZIP SHA-256'):
			self.verify(digest='0' * 64)
		with self.assertRaisesRegex(ValueError, 'Generation commit does not match'):
			self.verify(generation='2' * 40)

	def test_missing_duplicate_or_oversized_member(self):
		with self.assertRaisesRegex(ValueError, 'duplicate'):
			self.verify(self.zip('pico_fido.uf2'))
		old = self.members.pop('firmware.elf')
		with self.assertRaisesRegex(ValueError, 'missing'):
			self.verify()
		self.members['firmware.elf'] = old
		self.members['keycore-commit.txt'] = 'x' * 257
		with self.assertRaisesRegex(ValueError, 'Invalid member size'):
			self.verify()

	def test_uf2_manifest_and_bounds(self):
		self.members['pico_fido.uf2'] = block(flash.BASE + flash.BUDGETS['history48'])
		with self.assertRaisesRegex(ValueError, 'UF2 SHA256SUMS'):
			self.verify()
		self.members['SHA256SUMS'] = verify.sha256(self.members['pico_fido.uf2']) + '  pico_fido.uf2\n'
		with self.assertRaisesRegex(ValueError, 'outside firmware region'):
			self.verify()

	def test_wrong_history_format(self):
		self.members['history48-manifest.json'] = json.dumps(
			history.history48_manifest(self.members['pico_fido.uf2'], compact=False))
		with self.assertRaisesRegex(ValueError, 'matching trusted build manifest'):
			self.verify()

	def test_wrong_stack(self):
		self.members['firmware.elf'] = image_with_symbols()
		with self.assertRaisesRegex(ValueError, 'core0=8KiB'):
			self.verify()

	def test_same_resource_report_does_not_allow_mixed_firmware(self):
		elf = self.members['firmware.elf']
		prior = elf_size.measure(elf)
		elf[-1] ^= 1
		self.assertEqual(prior, elf_size.measure(elf))
		with self.assertRaisesRegex(ValueError, 'UF2 load bytes do not match ELF'):
			self.verify()

	def test_reject_page_not_backed_by_elf(self):
		uf2 = self.members['pico_fido.uf2']
		struct.pack_into('<I', uf2, 24, 2)
		uf2 += block(flash.BASE + 256, 1, 2)
		with self.assertRaisesRegex(ValueError, 'UF2 page not backed by the ELF'):
			elf_size.verify_history48_load_image(uf2, self.members['firmware.elf'])

	def test_reject_nonzero_padding(self):
		uf2 = self.members['pico_fido.uf2']
		uf2[35] = 1
		with self.assertRaisesRegex(ValueError, 'UF2 load bytes do not match ELF'):
			elf_size.verify_history48_load_image(uf2, self.members['firmware.elf'])

	def test_report_mismatch(self):
		self.members['elf-size.json'] = '{}'
		with self.assertRaisesRegex(ValueError, 'Resource report.*elf-size.json'):
			self.verify()


if __name__ == '__main__':
	unittest.main()
