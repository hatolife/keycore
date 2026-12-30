import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from check_rp2350_ram import SYMBOLS, check
from rp2350_stack import check_options


class RamTest(unittest.TestCase):
	def setUp(self):
		self.lines = [f'{address:x} A {name}' for name, address in zip(SYMBOLS, (0x20040000, 0x20080000, 0x20081000, 0x20082000, 0x20080000, 0x20081000))]
		self.minimum = (262144, 4096, 4096)

	def test_adjacent(self):
		self.assertEqual(check(self.lines, self.minimum), dict(heap=262144, core0=4096, core1=4096))

	def test_auth_guards(self):
		flags = ['-DPICO_STACK_SIZE=16384', '-DPICO_CORE1_STACK_SIZE=16384', '-DPICO_USE_STACK_GUARDS=1']
		names = ('crt0.S', 'runtime_init_stack_guard.c', 'multicore.c', 'newlib_interface.c')
		defaults = ' '.join(flags)
		rows = [dict(file=name, command=defaults) for name in names]
		check_options(rows)
		for row in rows:
			with self.assertRaises(ValueError): check_options([r for r in rows if r!=row])
			with self.assertRaises(ValueError): check_options(rows+[row])
			for flag in flags:
				for override in ('',flag.split('=')[0]+'=0',flag+' '+flag,flag+' -U'+flag[2:].split('=')[0]):
					row['command'] = defaults.replace(flag,override)
					with self.assertRaises(ValueError): check_options(rows)
			row['command'] = defaults+' -DPICO_RUNTIME_SKIP_INIT_PER_CORE_INSTALL_STACK_GUARD=1'
			with self.assertRaises(ValueError): check_options(rows)
			row['command'] = defaults

	def test_symbols(self):
		for lines in ([], self.lines[:-1], self.lines * 2, ['U __end__'] + self.lines[1:],
				['2004_0000 A __end__'] + self.lines[1:], ['20040000 ? __end__'] + self.lines[1:]):
			with self.assertRaises(ValueError):
				check(lines, self.minimum)

	def test_boundaries(self):
		for index, address in ((0, 0x1ffffff8), (3, 0x20082008), (1, 0x20080008), (2, 0x20080ff8), (4, 0x20080004), (5, 0x20080000)):
			lines = self.lines.copy()
			lines[index] = f'{address:x} A {SYMBOLS[index]}'
			with self.assertRaises(ValueError):
				check(lines, (1, 1, 1))

	def test_minimum(self):
		for i in range(3):
			for n in (0, self.minimum[i] + 1):
				sizes = list(self.minimum)
				sizes[i] = n
				with self.assertRaises(ValueError):
					check(self.lines, sizes)


if __name__ == '__main__':
	unittest.main()
