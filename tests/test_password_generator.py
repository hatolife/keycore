import itertools
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
from password_generator import AMBIGUOUS, CHARACTERS, DEFAULT_CLASSES, MAX_ATTEMPTS, generate_password


class PasswordGeneratorTest(unittest.TestCase):
	def test_all_class_combinations(self):
		for count in range(1, 5):
			for classes in itertools.combinations(DEFAULT_CLASSES, count):
				for length in (8, 24, 256):
					for exclude in (False, True):
						with self.subTest(classes=classes, length=length, exclude=exclude):
							value = generate_password(length, classes, exclude)
							self.assertEqual(len(value), length)
							self.assertTrue(set(value) <= set(''.join(CHARACTERS[c] for c in classes)))
							self.assertTrue(all(set(value) & set(CHARACTERS[c]) for c in classes))
							if exclude:
								self.assertFalse(set(value) & AMBIGUOUS)

	def test_default(self):
		value = generate_password()
		self.assertEqual(len(value), 24)
		self.assertTrue(all(set(value) & set(CHARACTERS[c]) for c in DEFAULT_CLASSES))

	def test_rejection(self):
		# 最初の候補は数字不足、次の候補は条件を満たす。候補の一部は再利用しない。
		with patch('password_generator.secrets.choice', side_effect=list('aaaaaaaaab12cd34')) as rng:
			self.assertEqual(generate_password(8, ('lower', 'digit')), 'ab12cd34')
			self.assertEqual(rng.call_count, 16)
			self.assertTrue(all(call.args == (CHARACTERS['lower']+CHARACTERS['digit'],) for call in rng.call_args_list))

	def test_invalid_options_before_rng(self):
		for args in ((True,), (7,), (257,), (8.0,), (8, ()), (8, 'lower'), (8, ('lower', 'lower')), (8, ('invalid',)), (8, ([],)), (8, ('lower',), 1)):
			with self.subTest(args=args), patch('password_generator.secrets.choice') as rng:
				with self.assertRaises(ValueError):
					generate_password(*args)
				rng.assert_not_called()

	def test_rng_failure(self):
		with patch('password_generator.secrets.choice', side_effect=OSError('entropy unavailable')):
			with self.assertRaises(OSError):
				generate_password()

	def test_retry_limit(self):
		with patch('password_generator.secrets.choice', return_value='a') as rng:
			with self.assertRaises(RuntimeError):
				generate_password(8, ('lower', 'digit'))
			self.assertEqual(rng.call_count, 8*MAX_ATTEMPTS)


if __name__ == '__main__':
	unittest.main()
