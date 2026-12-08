import importlib.util
from pathlib import Path
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location('oom', Path(__file__).resolve().parents[1] / 'scripts/stage-runtime-oom.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class StageRuntimeOomTest(unittest.TestCase):
	def fixture(self, root):
		files = {name: '\n\n'.join(old for old, _ in replacements) for name, replacements in MODULE.PATCHES.items()}
		for name, text in files.items():
			path = root / name
			path.parent.mkdir(parents=True, exist_ok=True)
			path.write_text(text, encoding='utf-8')
		return files

	def test_hooks(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			self.fixture(root)
			MODULE.stage(root)
			for name, replacements in MODULE.PATCHES.items():
				text = (root / name).read_text(encoding='utf-8')
				for _, new in replacements:
					self.assertEqual(text.count(new), 1)
			with self.assertRaises(ValueError):
				MODULE.stage(root)

	def test_mismatch_no_partial_changes(self):
		for name, replacements in MODULE.PATCHES.items():
			for old, _ in replacements:
				for replacement in ('unexpected', old + '\n' + old):
					with tempfile.TemporaryDirectory() as tmp:
						root = Path(tmp)
						files = self.fixture(root)
						files[name] = files[name].replace(old, replacement, 1)
						(root / name).write_text(files[name], encoding='utf-8')
						with self.assertRaises(ValueError):
							MODULE.stage(root)
						for path, text in files.items():
							self.assertEqual((root / path).read_text(encoding='utf-8'), text)


if __name__ == '__main__':
	unittest.main()
