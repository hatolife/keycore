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
10000010 <caller_b>:
10000010:       b.w 0x10000040 <__wrap_calloc>
10000014:       b.n 0x10000050 <_malloc_r>
10000018:       bl 0x10000060 <memp_malloc>
1000001c:       bl 0x10000062 <memp_malloc+0x2>
10000020:       bl 0x10000070 <_Znwj>
10000024:       bl 0x10000080 <__wrap___malloc_lock>
10000028:       bl 0x10000090 <keycore_runtime_try_calloc>
1000002c:       bl 0x10000094 <other>
'''.splitlines()
		r = MODULE.measure(lines)['targets']
		self.assertEqual(r['__wrap_calloc'],{'sites':3,'callers':{'caller_a':2,'caller_b':1}})
		self.assertEqual(set(r),{'__wrap_calloc','_malloc_r','memp_malloc','_Znwj','__wrap___malloc_lock','keycore_runtime_try_calloc'})
		self.assertTrue(all(r[name]['sites']==1 for name in r if name!='__wrap_calloc'))

	def test_empty_and_invalid(self):
		self.assertEqual(MODULE.measure(['10000000 <main>:'])['targets'],{})
		with self.assertRaises(ValueError): MODULE.measure(['not disassembly'])
		with self.assertRaises(ValueError): MODULE.measure(['10000000 <main>:','Disassembly of section .other:','10000010: bl 0x10000020 <malloc>'])


if __name__ == '__main__':
	unittest.main()
