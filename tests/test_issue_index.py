import importlib.util
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parent.parent / 'scripts' / 'update-issue-index.py'
SPEC = importlib.util.spec_from_file_location('issue_index', SCRIPT)
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class IndexTest(unittest.TestCase):
	def setUp(self):
		self.temp = tempfile.TemporaryDirectory()
		self.addCleanup(self.temp.cleanup)
		self.directory = Path(self.temp.name)
		self.parent = self.directory / '0001-parent.md'
		self.child = self.directory / '0002-child.md'
		self.parent.write_text('# 0001 親\n\n状態: 作業中\n進捗: 検証中\n', encoding='utf-8')
		self.child.write_text('# 0002 子 | 検証\n\n親: [0001 親](0001-parent.md)\n状態: 未着手\n進捗: 設計 | 実装待ち\n', encoding='utf-8')

	def test_render(self):
		result = MODULE.render(self.directory)
		self.assertIn('| ID | タイトル | 状態 | 進捗・残作業 | 親 |', result)
		self.assertIn('| [0002](0002-child.md) | 子 \\| 検証 | 未着手 | 設計 \\| 実装待ち | [0001](0001-parent.md) |', result)
		self.assertLess(result.index('[0001]'), result.index('[0002]'))

	def test_invalid(self):
		self.parent.unlink()
		with self.assertRaises(ValueError):
			MODULE.render(self.directory)
		self.parent.write_text('# 0001 親\n親: [0002 子](0002-child.md)\n状態: 作業中\n進捗: 検証中\n', encoding='utf-8')
		with self.assertRaises(ValueError):
			MODULE.render(self.directory)
		self.parent.write_text('# 0001 親\n', encoding='utf-8')
		with self.assertRaises(ValueError):
			MODULE.render(self.directory)

	def test_metadata(self):
		for metadata in ('状態: ホスト試験済み\n進捗: 検証中\n', '状態: 作業中\n', '状態: 作業中\n進捗: \n', '状態: 作業中\n進捗: A\n進捗: B\n', '状態: 作業中\n状態: 完了\n進捗: 検証中\n'):
			with self.subTest(metadata=metadata):
				self.parent.write_text('# 0001 親\n'+metadata, encoding='utf-8')
				with self.assertRaises(ValueError):
					MODULE.render(self.directory)

	def test_check(self):
		command = [sys.executable, str(SCRIPT), '--directory', str(self.directory)]
		self.assertEqual(subprocess.run(command).returncode, 0)
		self.assertEqual(subprocess.run(command + ['--check']).returncode, 0)
		self.child.write_text('# 0002 子\n親: [0001 親](0001-parent.md)\n状態: 完了\n進捗: 検証完了\n', encoding='utf-8')
		self.assertEqual(subprocess.run(command + ['--check'], capture_output=True).returncode, 1)
		self.assertEqual(subprocess.run(command).returncode, 0)
		self.assertEqual(subprocess.run(command + ['--check']).returncode, 0)


if __name__ == '__main__':
	unittest.main()
