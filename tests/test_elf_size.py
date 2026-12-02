import importlib.util
from pathlib import Path
import struct
import unittest

SPEC = importlib.util.spec_from_file_location('size', Path(__file__).resolve().parents[1] / 'scripts/elf-size.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


def image():
	# 既知のVMAとサイズを持つ最小のELF32セクション表を構築する。
	names = b'\0.text\0.data\0.bss\0.stack_dummy\0.shstrtab\0'
	payload = bytes(128)
	offset = 52 + len(payload)
	shoff = offset + len(names)
	entries = [(0,)*10, (1,1,2,0x10000000,52,64,0,0,4,0),
		(7,1,3,0x20000000,116,16,0,0,4,0),
		(13,8,3,0x20000010,132,48,0,0,4,0),
		(18,8,3,0x20040000,132,1024,0,0,4,0),
		(31,3,0,0,offset,len(names),0,0,1,0)]
	h = struct.pack('<16sHHIIIIIHHHHHH',b'\x7fELF\x01\x01\x01',2,40,1,0,0,shoff,0,52,0,0,40,len(entries),5)
	return bytearray(h+payload+names+b''.join(struct.pack('<10I',*e) for e in entries))


class ElfSizeTest(unittest.TestCase):
	def test_report(self):
		r = MODULE.measure(image())
		self.assertEqual(r['ram_allocated_section_bytes'],1088)
		self.assertEqual(r['ram_unallocated_section_bytes'],270336-1088)
		self.assertEqual(r['flash_mapped_section_bytes'],64)
		self.assertEqual([e['name'] for e in r['ram_sections']],['.data','.bss','.stack_dummy'])
		self.assertEqual(r['other_allocated_sections'],[])

	def test_ranges(self):
		self.assertEqual(MODULE.union_size([(0,8),(4,12),(20,24),(20,22)]),16)
		b = image(); shoff, = struct.unpack_from('<I',b,32)
		struct.pack_into('<I',b,shoff+40*4+12,0x21000000)
		r = MODULE.measure(b)
		self.assertEqual(r['ram_allocated_section_bytes'],64)
		self.assertEqual(r['other_allocated_sections'][0]['name'],'.stack_dummy')

	def test_invalid(self):
		b = image()
		for bad in (b'',b[:-1],b[:51]):
			with self.assertRaises(ValueError):
				MODULE.measure(bad)
		for off in (0,4,5,18,40,46,50):
			bad = b[:]; bad[off] ^= 0xff
			with self.assertRaises(ValueError):
				MODULE.measure(bad)


if __name__ == '__main__':
	unittest.main()
