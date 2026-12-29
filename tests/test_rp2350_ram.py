import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from check_rp2350_ram import SYMBOLS, check


class RamTest(unittest.TestCase):
	def setUp(self):
		self.lines = [f'{address:x} A {name}' for name, address in zip(SYMBOLS, (0x20040000, 0x20080000, 0x20081000, 0x20082000, 0x20080000, 0x20081000))]
		self.minimum = (262144, 4096, 4096)

	def test_adjacent(self):
		self.assertEqual(check(self.lines, self.minimum), dict(heap=262144, core0=4096, core1=4096))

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
