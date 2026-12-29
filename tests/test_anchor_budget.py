import unittest
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from anchor_budget import budget


class BudgetTest(unittest.TestCase):
	def test_exact(self):
		self.assertEqual(budget(10, [1, 2, 3, 4], [2, 1, 3], [200, 99, 300], 0),
			dict(counter=(200, 200, 10), tag=(100, 99, 9), flash=(300, 300, 10)))

	def test_round_down(self):
		self.assertEqual(budget(1, [1, 0, 0, 0], [1]*3, [101, 0, 2], 20)['counter'], (1, 80, 80))

	def test_exhaustion(self):
		self.assertEqual(budget(1, [0, 0, 0, 1], [1]*3, [0]*3, 0)['flash'], (1, 0, 0))

	def test_invalid(self):
		for i, value in ((0, 0), (1, [0]*4), (1, [-1, 2, 3, 4]), (2, [0]*3), (3, [-1]*3), (4, 100), (4, -1)):
			args = [1, [1]*4, [1]*3, [1]*3, 0]
			args[i] = value
			with self.assertRaises(ValueError):
				budget(*args)


if __name__ == '__main__':
	unittest.main()
