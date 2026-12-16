import importlib.util
from pathlib import Path
import struct
import unittest

SPEC = importlib.util.spec_from_file_location('size', Path(__file__).resolve().parents[1] / 'scripts/firmware-size.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def block(address, index=0, count=1):
	b = bytearray(512)
	struct.pack_into('<8I', b, 0, 0x0a324655, 0x9e5d5157, 0x2000, address, 256, index, count, 0xe48bff56)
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
			self.assertEqual(MODULE.measure(block(b,0,2)+block(b+budget-256,1,2),profile)['headroom_bytes'],0)
			with self.assertRaises(ValueError):
				MODULE.measure(block(b,0,2)+block(b+budget,1,2),profile)
		for percent,warning in ((79,'none'),(81,'attention'),(91,'critical')):
			address = b + (0x100000*percent//100//256)*256
			self.assertEqual(MODULE.measure(block(b,0,2)+block(address,1,2),'auth')['warning'],warning)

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
