import importlib.util
from pathlib import Path
import struct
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
		s = 'MEMORY { INCLUDE "pico_flash_region.ld"\nRAM(rwx) : ORIGIN = 0x20000000, LENGTH = 256k }'
		self.assertEqual(MODULE.reserve(s), s.replace('INCLUDE "pico_flash_region.ld"', 'FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 0xfe000'))
		for bad in ('', s+s):
			with self.assertRaises(ValueError):
				MODULE.reserve(bad)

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


if __name__ == '__main__':
	unittest.main()
