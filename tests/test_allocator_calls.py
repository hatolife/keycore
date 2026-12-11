import importlib.util
from pathlib import Path
import unittest

SPEC = importlib.util.spec_from_file_location('allocator_calls',Path(__file__).resolve().parents[1]/'scripts/allocator-calls.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class AllocatorCallsTest(unittest.TestCase):
	def test_direct_branches(self):
		lines = '''Disassembly of section .text:
10000000 <caller_a>:
10000000:       bl  0x10000040 <__wrap_calloc>
10000004:       bl  0x10000040 <__wrap_calloc>
10000008:       blx r3
1000000a:       bne 0x10000040 <__wrap_calloc>
1000000c:       b 0x10000010 <caller_a+0x10>
1000000e:       cbnz r0, 0x10000040 <__wrap_calloc>
10000010 <caller_b>:
10000010:       b.w 0x10000040 <__wrap_calloc>
10000014:       b.n 0x10000050 <_malloc_r>
10000018:       bl 0x10000060 <memp_malloc>
1000001c:       bl 0x10000062 <memp_malloc+0x2>
10000020:       bl 0x10000070 <_Znwj>
10000024:       bl 0x10000080 <__wrap___malloc_lock>
10000028:       bl 0x10000090 <keycore_runtime_try_calloc>
1000002c:       bl 0x10000094 <other>
10000030:       beq.n 10000070 <_Znwj>
10000032:       bl 0x10000072 <_Znwj+0x2>
10000036:       bne.w 0x1000006e <_Znwj-0x2>
1000003a:       cbz r7, 10000060 <memp_malloc>
1000003c:       bx lr
'''.splitlines()
		r = MODULE.measure(lines)['targets']
		self.assertEqual(r['__wrap_calloc'],{'sites':5,'callers':{'caller_a':4,'caller_b':1}})
		self.assertEqual(set(r),{'__wrap_calloc','_malloc_r','memp_malloc','_Znwj','__wrap___malloc_lock','keycore_runtime_try_calloc'})
		self.assertEqual(r['_Znwj'],{'sites':2,'callers':{'caller_b':2}})
		self.assertEqual(r['memp_malloc'],{'sites':2,'callers':{'caller_b':2}})
		self.assertTrue(all(r[name]['sites']==1 for name in r if name not in {'__wrap_calloc','_Znwj','memp_malloc'}))

	def test_indirect_candidates(self):
		lines = '''Disassembly of section .text:
10000000 <caller_a>:
10000000: blx r3
10000002: blx ip
10000004: bx lr
10000006: bx r14
10000008: bx r4
1000000a: blx 10000080 <malloc>
10000010 <caller_b>:
10000010: blx r12
10000012: bx ip
10000014: bxne r7
10000016: bx lr
10000018: pop {r4, pc}
'''.splitlines()
		r = MODULE.measure(lines)
		self.assertEqual(r['targets'],{'malloc':{'sites':1,'callers':{'caller_a':1}}})
		self.assertEqual(r['indirect_candidates'],{'blx':{'sites':3,'callers':{'caller_a':2,'caller_b':1}},'bx':{'sites':3,'callers':{'caller_a':1,'caller_b':2}}})
		self.assertEqual(MODULE.measure(['10000000 <main>:'])['indirect_candidates'],{'blx':{'sites':0,'callers':{}},'bx':{'sites':0,'callers':{}}})
		with self.assertRaises(ValueError): MODULE.measure(['10000000 <main>:','Disassembly of section .other:','10000010: blx r3'])

	def test_empty_and_invalid(self):
		self.assertEqual(MODULE.measure(['10000000 <main>:'])['targets'],{})
		with self.assertRaises(ValueError): MODULE.measure(['not disassembly'])
		with self.assertRaises(ValueError): MODULE.measure(['10000000 <main>:','Disassembly of section .other:','10000010: bl 0x10000020 <malloc>'])


if __name__ == '__main__':
	unittest.main()
