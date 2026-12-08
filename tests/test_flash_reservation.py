import importlib.util
import json
from pathlib import Path
import struct
import shutil
import subprocess
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location('reserve', Path(__file__).resolve().parents[1] / 'scripts/reserve-keymap-flash.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def block(address, index=0, count=1, flags=0x2000, family=MODULE.FAMILY, size=256):
	b = bytearray(512)
	struct.pack_into('<8I', b, 0, 0x0a324655, 0x9e5d5157, flags, address, size, index, count, family)
	struct.pack_into('<I', b, 508, 0x0ab16f30)
	return b


class ReservationTest(unittest.TestCase):
	def test_linker(self):
		s = 'MEMORY { INCLUDE "pico_flash_region.ld"\nRAM(rwx) : ORIGIN = 0x20000000, LENGTH = 256k }\nSECTIONS { .text : { __flash_binary_start = .; *(.text) __flash_binary_end = .; } > FLASH }\n'
		result = MODULE.reserve(s)
		self.assertTrue(result.startswith(s.replace('INCLUDE "pico_flash_region.ld"', 'FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 0xfe000')))
		self.assertIn('__keycore_reserved_start = ORIGIN(FLASH) + LENGTH(FLASH);', result)
		for bad in ('', s+s, s.replace('__flash_binary_end','missing')):
			with self.assertRaises(ValueError):
				MODULE.reserve(bad)

	@unittest.skipUnless(all(shutil.which(x) for x in ('as','ld','nm')), 'GNU assembler/linker required')
	def test_linker_boundaries(self):
		s = 'MEMORY { INCLUDE "pico_flash_region.ld" }\nSECTIONS { .text : { __flash_binary_start = .; *(.text) __flash_binary_end = .; } > FLASH }\n'
		with tempfile.TemporaryDirectory() as directory:
			p = Path(directory)
			(p/'reserved.ld').write_text(MODULE.reserve(s))
			for size,success in ((0xfe000,True),(0xfe001,False)):
				(p/'image.s').write_text('.text\n.space '+str(size)+'\n')
				subprocess.run(['as','-o',str(p/'image.o'),str(p/'image.s')],check=True)
				r = subprocess.run(['ld','-T',str(p/'reserved.ld'),'-o',str(p/'image.elf'),str(p/'image.o')],capture_output=True)
				self.assertEqual(r.returncode==0,success,r.stderr)
				if success:
					out = subprocess.check_output(['nm',str(p/'image.elf')],text=True)
					symbols = {line.split()[-1]:int(line.split()[0],16) for line in out.splitlines()}
					self.assertEqual(symbols['__keycore_reserved_start'],0x100fe000)
					self.assertEqual(symbols['__keycore_reserved_end'],0x10100000)
					self.assertEqual(symbols['__flash_binary_end'],0x100fe000)

	def test_uf2(self):
		b = MODULE.BASE
		limit = MODULE.LIMIT
		self.assertEqual(MODULE.verify_uf2(block(b)), 1)
		self.assertEqual(MODULE.verify_uf2(block(limit-256, 1, 2)+block(b, 0, 2)), 2)
		for bad in (b'', block(b)[:-1], block(limit), block(0x10100000), block(0x20000000), block(b+1), block(b+256), block(b, flags=0), block(b, family=0), block(b, size=512), block(b, count=2), block(b, 0, 2)+block(b+256, 0, 2), block(b, 0, 2)+block(b, 1, 2)):
			with self.assertRaises(ValueError):
				MODULE.verify_uf2(bad)
		bad = block(b)
		bad[508] ^= 1
		with self.assertRaises(ValueError):
			MODULE.verify_uf2(bad)

	@unittest.skipUnless(all(shutil.which(x) for x in ('as','ld','nm')), 'GNU assembler/linker required')
	def test_history_linker_boundaries(self):
		s = 'MEMORY { INCLUDE "pico_flash_region.ld" }\nSECTIONS { .text : { __flash_binary_start = .; *(.text) __flash_binary_end = .; } > FLASH }\n'
		with tempfile.TemporaryDirectory() as directory:
			p = Path(directory)
			(p/'history.ld').write_text(MODULE.reserve(s, True))
			for size, success in ((0xfa000, True), (0xfa001, False)):
				(p/'image.s').write_text('.text\n.space '+str(size)+'\n')
				subprocess.run(['as','-o',str(p/'image.o'),str(p/'image.s')],check=True)
				r = subprocess.run(['ld','-T',str(p/'history.ld'),'-o',str(p/'image.elf'),str(p/'image.o')],capture_output=True)
				self.assertEqual(r.returncode==0,success,r.stderr)
				if success:
					out = subprocess.check_output(['nm',str(p/'image.elf')],text=True)
					symbols = {line.split()[-1]:int(line.split()[0],16) for line in out.splitlines()}
					self.assertEqual(symbols['__keycore_reserved_start'],0x100fa000)
					self.assertEqual(symbols['__keycore_reserved_end'],0x10100000)
					self.assertEqual(symbols['__flash_binary_end'],0x100fa000)

	def test_history_uf2(self):
		b = MODULE.BASE
		limit = MODULE.HISTORY_LIMIT
		self.assertEqual(MODULE.verify_uf2(block(limit-256, 1, 2)+block(b, 0, 2), True), 2)
		for address in (limit, 0x100fc000, 0x100fe000, 0x10100000):
			with self.assertRaises(ValueError):
				MODULE.verify_uf2(block(b, 0, 2)+block(address, 1, 2), True)
		self.assertEqual(MODULE.verify_uf2(block(b, 0, 2)+block(limit, 1, 2)), 2)

	@unittest.skipUnless(all(shutil.which(x) for x in ('as','ld','nm')), 'GNU assembler/linker required')
	def test_history48_linker_boundaries(self):
		s = 'MEMORY { INCLUDE "pico_flash_region.ld" }\nSECTIONS { .text : { __flash_binary_start = .; *(.text) __flash_binary_end = .; } > FLASH }\n'
		with tempfile.TemporaryDirectory() as directory:
			p = Path(directory)
			(p/'history.ld').write_text(MODULE.reserve(s, history48=True))
			for size, success in ((0xf4000, True), (0xf4001, False)):
				(p/'image.s').write_text('.text\n.space '+str(size)+'\n')
				subprocess.run(['as','-o',str(p/'image.o'),str(p/'image.s')],check=True)
				r = subprocess.run(['ld','-T',str(p/'history.ld'),'-o',str(p/'image.elf'),str(p/'image.o')],capture_output=True)
				self.assertEqual(r.returncode==0,success,r.stderr)
				if success:
					out = subprocess.check_output(['nm',str(p/'image.elf')],text=True)
					symbols = {line.split()[-1]:int(line.split()[0],16) for line in out.splitlines()}
					self.assertEqual(symbols['__keycore_reserved_start'],0x100f4000)
					self.assertEqual(symbols['__keycore_reserved_end'],0x10100000)
					self.assertEqual(symbols['__flash_binary_end'],0x100f4000)

	def test_history48_uf2(self):
		b = MODULE.BASE
		limit = MODULE.HISTORY_48_LIMIT
		self.assertEqual(MODULE.verify_uf2(block(limit-256, 1, 2)+block(b, 0, 2), history48=True), 2)
		for address in (limit, 0x100f9000, 0x100fa000, 0x100fe000, 0x10100000):
			with self.assertRaises(ValueError):
				MODULE.verify_uf2(block(b, 0, 2)+block(address, 1, 2), history48=True)
		self.assertEqual(MODULE.verify_uf2(block(b, 0, 2)+block(limit, 1, 2), True), 2)
		with self.assertRaises(ValueError):
			MODULE.verify_uf2(block(b), True, True)
		with self.assertRaises(ValueError):
			MODULE.reserve('MEMORY { INCLUDE "pico_flash_region.ld" } __flash_binary_start __flash_binary_end', True, True)

	def test_history48_update(self):
		data = block(MODULE.BASE)
		manifest = MODULE.history48_manifest(data)
		self.assertEqual(MODULE.verify_history48_update(data, manifest), 1)
		for key, value in (('version', True), ('board', 'pico'), ('layout', 'reserved'), ('format', 'KCKM1'), ('reserved_start', MODULE.LIMIT), ('sha256', '0'*64)):
			with self.assertRaises(ValueError):
				MODULE.verify_history48_update(data, dict(manifest, **{key: value}))
		for bad in ({}, [], dict(manifest, unknown=1)):
			with self.assertRaises(ValueError):
				MODULE.verify_history48_update(data, bad)
		changed = bytearray(data)
		changed[32] ^= 1
		with self.assertRaises(ValueError):
			MODULE.verify_history48_update(changed, manifest)
		with self.assertRaises(ValueError):
			MODULE.verify_history48_update(block(MODULE.BASE, 0, 2)+block(MODULE.HISTORY_48_LIMIT, 1, 2), manifest)
		with tempfile.TemporaryDirectory() as directory:
			p = Path(directory)
			uf2, meta = p/'image.uf2', p/'manifest.json'
			uf2.write_bytes(data)
			cli = [shutil.which('python3'), MODULE.__file__]
			self.assertNotEqual(subprocess.run(cli+['verify-history48-update',str(uf2),str(meta)],capture_output=True).returncode,0)
			subprocess.run(cli+['history48-manifest',str(uf2),str(meta)],check=True)
			self.assertEqual(json.loads(meta.read_text()),manifest)
			subprocess.run(cli+['verify-history48-update',str(uf2),str(meta)],check=True)
			compact = MODULE.history48_manifest(data, compact=True)
			self.assertEqual(compact['format'], 'KCH2/KCHI2')
			self.assertEqual(MODULE.verify_history48_update(data, compact, compact=True), 1)
			with self.assertRaises(ValueError):
				MODULE.verify_history48_update(data, compact)
			with self.assertRaises(ValueError):
				MODULE.verify_history48_update(data, manifest, compact=True)
			self.assertNotEqual(subprocess.run(cli+['verify-history48-update','--compact-history',str(uf2),str(meta)],capture_output=True).returncode,0)
			subprocess.run(cli+['history48-manifest','--compact-history',str(uf2),str(meta)],check=True)
			self.assertEqual(json.loads(meta.read_text()),compact)
			subprocess.run(cli+['verify-history48-update','--compact-history',str(uf2),str(meta)],check=True)
			self.assertNotEqual(subprocess.run(cli+['verify-history48-update',str(uf2),str(meta)],capture_output=True).returncode,0)


if __name__ == '__main__':
	unittest.main()
