import importlib.util
from pathlib import Path
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location('stack_usage', Path(__file__).resolve().parents[1] / 'scripts/stack-usage.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class StackUsageTest(unittest.TestCase):
	def test_frames(self):
		with tempfile.TemporaryDirectory() as d:
			root = Path(d)
			(root/'nested').mkdir()
			(root/'first.su').write_text('a.cpp:1:2:foo\t128\tstatic\na.cpp:2:3:bar\t64\tdynamic\n')
			(root/'nested/second.su').write_text('b.cpp:2:3:foo\t256\tdynamic,bounded\n')
			r = MODULE.measure(root)
			self.assertEqual((r['files'],r['functions'],r['unbounded_dynamic_frames']),(2,3,1))
			self.assertEqual([f['bytes'] for f in r['frames']],[256,128,64])
			self.assertEqual(r['frames'][0]['unit'],'nested/second.su')

	def test_invalid(self):
		with tempfile.TemporaryDirectory() as d:
			root = Path(d)
			with self.assertRaises(ValueError):
				MODULE.measure(root)
			for line in ('','x\tbad\tstatic','x\t-1\tstatic','x\t12\tunknown','\t12\tstatic','x\t١\tstatic'):
				(root/'bad.su').write_text(line)
				with self.assertRaises(ValueError):
					MODULE.measure(root)


if __name__ == '__main__':
	unittest.main()
