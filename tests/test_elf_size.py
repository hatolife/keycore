import importlib.util
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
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


def image_with_symbols(values=None, objects=()):
	# 実SDKのシンボル配置と同じ絶対値・ダミーセクションを模擬する。
	b = image()
	old_shoff, = struct.unpack_from('<I',b,32)
	entries = [list(struct.unpack_from('<10I',b,old_shoff+i*40)) for i in range(6)]
	data = b[:old_shoff]
	old_names = bytes(data[entries[5][4]:entries[5][4]+entries[5][5]])
	names = old_names+b'.strtab\0.symtab\0.stack1_dummy\0.scratch_y\0'
	entries[5][4:6] = [len(data),len(names)]; data += names
	entries[4][0] = names.index(b'.stack1_dummy'); entries[4][3] = 0x20040000
	entries.append([names.index(b'.scratch_y'),8,3,0x20041000,0,128,0,0,4,0])
	if values is None:
		values = dict(zip(MODULE.LINKER_SYMBOLS,(0x20000040,0x20040000,0x20042000,0x20042000,0x20040c00,0x20041000)))
	strings, symbols = bytearray(b'\0'), bytearray(16)
	for name,value in values.items():
		symbols += struct.pack('<IIIBBH',len(strings),value,0,16,0,0xfff1)
		strings += name.encode('ascii')+b'\0'
	for name,address,size,kind,section in objects:
		symbols += struct.pack('<IIIBBH',len(strings),address,size,kind,0,section)
		strings += name.encode('ascii')+b'\0'
	entries.append([names.index(b'.strtab'),3,0,0,len(data),len(strings),0,0,1,0]); data += strings
	entries.append([names.index(b'.symtab'),2,0,0,len(data),len(symbols),7,1,4,16]); data += symbols
	struct.pack_into('<I',data,32,len(data)); struct.pack_into('<H',data,48,len(entries))
	data += b''.join(struct.pack('<10I',*entry) for entry in entries)
	return data


class ElfSizeTest(unittest.TestCase):
	def test_report(self):
		r = MODULE.measure(image())
		self.assertEqual(r['ram_allocated_section_bytes'],1088)
		self.assertEqual(r['ram_unallocated_section_bytes'],270336-1088)
		self.assertEqual(r['flash_mapped_section_bytes'],64)
		self.assertEqual([e['name'] for e in r['ram_sections']],['.data','.bss','.stack_dummy'])
		self.assertEqual(r['other_allocated_sections'],[])
		self.assertEqual(r['linker_ram']['status'],'unavailable')

	def test_ranges(self):
		self.assertEqual(MODULE.union_size([(0,8),(4,12),(20,24),(20,22)]),16)
		b = image(); shoff, = struct.unpack_from('<I',b,32)
		struct.pack_into('<I',b,shoff+40*4+12,0x21000000)
		r = MODULE.measure(b)
		self.assertEqual(r['ram_allocated_section_bytes'],64)
		self.assertEqual(r['other_allocated_sections'][0]['name'],'.stack_dummy')

	def test_linker_bounds(self):
		r = MODULE.measure(image_with_symbols())['linker_ram']
		self.assertEqual(r['status'],'available')
		self.assertEqual(r['heap_address_span_bytes'],0x40000-64)
		self.assertEqual(r['stacks'],[{'core':0,'linker_reserved_bytes':0,'contiguous_bytes_below_top':3968,'bytes_below_reservation':3968},{'core':1,'linker_reserved_bytes':1024,'contiguous_bytes_below_top':4096,'bytes_below_reservation':3072}])

	def test_extended_layout(self):
		values = dict(zip(MODULE.LINKER_SYMBOLS,(0x20000040,0x2003c000,0x20040000,0x20042000,0x2003c000,0x20040000)))
		b=image_with_symbols(values); shoff, = struct.unpack_from('<I',b,32)
		struct.pack_into('<I',b,shoff+40*4+12,0x2003c000)
		struct.pack_into('<I',b,shoff+40*4+20,16384)
		struct.pack_into('<I',b,shoff+40*6+20,0)
		# GCCのcore0ダミーがSHF_ALLOCを持たない場合もシンボルから予約量を得る。
		r=MODULE.measure(b)['linker_ram']; self.assertEqual(r['status'],'available')
		self.assertEqual(r['heap_address_span_bytes'],0x3c000-64)
		self.assertEqual([s['linker_reserved_bytes'] for s in r['stacks']],[8192,16384])
		self.assertEqual([s['bytes_below_reservation'] for s in r['stacks']],[0,0])
		struct.pack_into('<I',b,shoff+40*6+20,128)
		self.assertEqual(MODULE.measure(b)['linker_ram']['status'],'overlapping_layout')

	def test_pico2_layout(self):
		values = dict(zip(MODULE.LINKER_SYMBOLS,(0x20010000,0x2007a000,0x2007e000,0x20082000,0x2007a000,0x2007e000)))
		b = image_with_symbols(values)
		shoff, = struct.unpack_from('<I',b,32)
		struct.pack_into('<I',b,shoff+40*4+12,0x2007a000)
		struct.pack_into('<I',b,shoff+40*4+20,16384)
		struct.pack_into('<I',b,shoff+40*6+20,0)
		r = MODULE.measure(b,pico2=True)
		MODULE.require_runtime_stacks(r,pico2=True)
		self.assertEqual(r['ram_capacity_bytes'],520*1024)
		self.assertEqual(r['linker_ram']['heap_address_span_bytes'],0x6a000)
		with self.assertRaises(ValueError): MODULE.require_runtime_stacks(r)
		with self.assertRaises(ValueError): MODULE.require_runtime_stacks(MODULE.measure(b))
		with self.assertRaises(ValueError): MODULE.measure(b,True,pico2=True)
		struct.pack_into('<I',b,shoff+40*2+12,0x2007a010)
		with self.assertRaises(ValueError): MODULE.require_runtime_stacks(MODULE.measure(b,pico2=True),pico2=True)

	def test_require_runtime_stacks(self):
		values = dict(zip(MODULE.LINKER_SYMBOLS,(0x20000040,0x2003c000,0x20040000,0x20042000,0x2003c000,0x20040000)))
		def extended(symbols):
			b = image_with_symbols(symbols); shoff, = struct.unpack_from('<I',b,32)
			struct.pack_into('<I',b,shoff+40*4+12,0x2003c000)
			struct.pack_into('<I',b,shoff+40*4+20,16384)
			struct.pack_into('<I',b,shoff+40*6+20,0)
			return b
		valid = extended(values)
		MODULE.require_runtime_stacks(MODULE.measure(valid))
		missing = dict(values); del missing['__StackBottom']
		empty = dict(values, __end__=0x2003c000)
		overlap = valid[:]; shoff, = struct.unpack_from('<I',overlap,32)
		struct.pack_into('<I',overlap,shoff+40*6+20,128)
		unknown = valid[:]; struct.pack_into('<I',unknown,shoff+40*3+12,0x21000000)
		for bad in (image(),image_with_symbols(),extended(missing),extended(empty),overlap,unknown):
			with self.assertRaises(ValueError):
				MODULE.require_runtime_stacks(MODULE.measure(bad))
		# 通常のレポート生成は維持し、評価版の指定時だけ拒否する。
		with tempfile.TemporaryDirectory() as d:
			elf, out = Path(d)/'test.elf', Path(d)/'report.json'
			cmd = [sys.executable, str(SPEC.origin), str(elf), '--output', str(out)]
			elf.write_bytes(image_with_symbols())
			result = subprocess.run(cmd+['--require-runtime-stacks'], capture_output=True)
			self.assertEqual(result.returncode,1)
			self.assertFalse(out.exists())
			self.assertEqual(subprocess.run(cmd, capture_output=True).returncode,0)
			elf.write_bytes(valid)
			self.assertEqual(subprocess.run(cmd+['--require-runtime-stacks'], capture_output=True).returncode,0)

	def test_linker_bounds_errors(self):
		values = dict(zip(MODULE.LINKER_SYMBOLS,(0x20000040,0x20040000,0x20042000,0x20042000,0x20040c00,0x20041000)))
		for key,value,status in [('__end__',0x20000020,'overlapping_layout'),('__HeapLimit',0x20041000,'unsupported_linker_layout'),('__StackOneBottom',0x20040800,'unsupported_linker_layout')]:
			bad = dict(values); bad[key] = value
			self.assertEqual(MODULE.measure(image_with_symbols(bad))['linker_ram']['status'],status)
		del values['__StackBottom']
		self.assertEqual(MODULE.measure(image_with_symbols(values))['linker_ram']['status'],'unavailable')
		b = image_with_symbols(); shoff, = struct.unpack_from('<I',b,32)
		for field,value in [(6,99),(9,0),(4,len(b))]:
			bad = b[:]; struct.pack_into('<I',bad,shoff+8*40+field*4,value)
			with self.assertRaises(ValueError):
				MODULE.measure(bad)

	def test_lwip_pools(self):
		pool=('memp_memory_PBUF_POOL_base',0x20000010,16,1,3)
		heap=('ram_heap',0x20000020,20,1,3)
		stats=('lwip_stats',0x20000034,4,1,3)
		b=image_with_symbols(objects=(pool,heap,stats,pool))
		r=MODULE.measure(b,True)
		self.assertEqual(r['lwip_pools']['status'],'available')
		self.assertEqual(r['lwip_pools']['static_pool_bytes'],16)
		self.assertEqual(r['lwip_pools']['static_heap_bytes'],20)
		self.assertEqual(r['lwip_pools']['known_backing_bytes'],36)
		self.assertEqual(r['ram_allocated_section_bytes'],MODULE.measure(b)['ram_allocated_section_bytes'])
		self.assertNotIn('lwip_pools',MODULE.measure(b))
		self.assertEqual(MODULE.measure(image(),True)['lwip_pools']['status'],'not_found')
		self.assertIsNone(MODULE.measure(image_with_symbols(objects=(heap,)),True)['lwip_pools']['static_heap_bytes'])
		self.assertIsNone(MODULE.measure(image_with_symbols(objects=(pool,)),True)['lwip_pools']['static_heap_bytes'])
		self.assertEqual(MODULE.measure(image_with_symbols(objects=(heap,stats)),True)['lwip_pools']['static_heap_bytes'],20)
		with tempfile.TemporaryDirectory() as d:
			elf=Path(d)/'test.elf'; elf.write_bytes(b)
			r=subprocess.run([sys.executable,str(SPEC.origin),str(elf),'--lwip-pools'],capture_output=True,text=True)
			self.assertEqual(r.returncode,0,r.stderr)
			self.assertIn('"known_backing_bytes": 36',r.stdout)

	def test_lwip_pools_invalid(self):
		pool=('memp_memory_TCP_SEG_base',0x20000010,16,1,3)
		for bad in (('ram_heap',0x2000001c,8,1,3),('ram_heap',0x2000003c,8,1,3),('ram_heap',0x10000000,8,1,1),('ram_heap',0x20000020,0,1,3),('ram_heap',0x20000020,8,2,3),('ram_heap',0x20000020,8,1,0xfff1),('memp_memory_TCP_SEG_base',0x20000020,16,1,3)):
			with self.subTest(bad=bad), self.assertRaises(ValueError):
				MODULE.measure(image_with_symbols(objects=(pool,bad)),True)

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
