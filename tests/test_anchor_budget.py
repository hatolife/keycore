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

	def test_measured(self):
		rows = budget(3653, [100, 10, 5, 5], [1]*3, [600000, 1000000, 1000000], 20, successes=10, keep_last=True)
		self.assertEqual(rows['counter'], (511420, 480000, 3428))
		self.assertEqual(rows['tag'], (511420, 800000, 5714))

	def test_assertions(self):
		rows = budget(3653, [100, 10, 5, 0], [1]*3, [1000000]*3, 20, successes=10, assertions=100, keep_last=True)
		self.assertEqual(rows['counter'], (858455, 800000, 3404))
		self.assertEqual(budget(3653, [0]*4, [1]*3, [365301]*3, 0, assertions=100, keep_last=True)['tag'],
			(365300, 365300, 3653))
		with self.assertRaises(ValueError):
			budget(1, [1]*4, [1]*3, [100]*3, 0, assertions=-1)

	def test_keep_one_commit(self):
		self.assertEqual(budget(1, [0]*4, [2, 1, 3], [4, 1, 2], 0, successes=1, keep_last=True),
			dict(counter=(4, 2, 0), tag=(2, 0, 0), flash=(6, 0, 0)))
		with self.assertRaises(ValueError):
			budget(1, [1]*4, [1]*3, [100]*3, 0, successes=-1)

	def test_invalid(self):
		for i, value in ((0, 0), (1, [0]*4), (1, [-1, 2, 3, 4]), (2, [0]*3), (3, [-1]*3), (4, 100), (4, -1)):
			args = [1, [1]*4, [1]*3, [1]*3, 0]
			args[i] = value
			with self.assertRaises(ValueError):
				budget(*args)


if __name__ == '__main__':
	unittest.main()
