import importlib.util
from pathlib import Path
import struct
import unittest

SPEC = importlib.util.spec_from_file_location('size', Path(__file__).resolve().parents[1] / 'scripts/firmware-size.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def block(address, index=0, count=1, family=0xe48bff56):
	b = bytearray(512)
	struct.pack_into('<8I', b, 0, 0x0a324655, 0x9e5d5157, 0x2000, address, 256, index, count, family)
	struct.pack_into('<I', b, 508, 0x0ab16f30)
	return b


class SizeTest(unittest.TestCase):
	def test_sparse(self):
		b = MODULE.BASE
		r = MODULE.measure(block(b+1024,1,2)+block(b,0,2), 'auth')
		self.assertEqual((r['uf2_bytes'],r['payload_bytes'],r['flash_span_bytes'],r['gap_bytes']), (1024,512,1280,768))
		self.assertEqual(r['headroom_bytes'],0x100000-1280)

	def test_budgets(self):
		b = MODULE.BASE
		for profile,budget in MODULE.BUDGETS.items():
			family = 0xe48bff59 if profile in ('rp2350-zero-auth', 'pico2-auth') else 0xe48bff56
			self.assertEqual(MODULE.measure(block(b,0,2,family)+block(b+budget-256,1,2,family),profile)['headroom_bytes'],0)
			with self.assertRaises(ValueError):
				MODULE.measure(block(b,0,2,family)+block(b+budget,1,2,family),profile)
		for percent,warning in ((79,'none'),(81,'attention'),(91,'critical')):
			address = b + (0x100000*percent//100//256)*256
			self.assertEqual(MODULE.measure(block(b,0,2)+block(address,1,2),'auth')['warning'],warning)

	def test_rp2350_absolute_block(self):
		profile = 'rp2350-zero-auth'
		firmware = block(MODULE.BASE, family=0xe48bff59)
		metadata = block(0x10ffff00, 0, 2, 0xe48bff57)
		struct.pack_into('<I', metadata, 8, 0xa000)
		metadata[32:288] = b'\xef' * 256
		struct.pack_into('<I', metadata, 288, 0x9957e304)
		result = MODULE.measure(metadata+firmware, profile)
		self.assertEqual((result['uf2_bytes'],result['payload_bytes'],result['flash_span_bytes']), (1024,256,256))
		self.assertEqual(MODULE.measure(firmware, profile)['flash_span_bytes'],256)
		for bad in (firmware+metadata, metadata+metadata+firmware, block(MODULE.BASE)):
			with self.assertRaises(ValueError):
				MODULE.measure(bad, profile)
		metadata[288] = 0
		with self.assertRaises(ValueError):
			MODULE.measure(metadata+firmware, profile)

	def test_invalid(self):
		b = MODULE.BASE
		for bad in (b'',block(b)[:-1],block(b+1),block(b+256),block(b,0,2),block(b,0,2)+block(b,1,2),block(b,0,2)+block(b+256,0,2)):
			with self.assertRaises(ValueError):
				MODULE.measure(bad,'reserved')
		for off in (0,8,16,28,508):
			bad = block(b); bad[off] ^= 1
			with self.assertRaises(ValueError):
				MODULE.measure(bad,'auth')


if __name__ == '__main__':
	unittest.main()
