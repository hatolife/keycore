import importlib.util
import json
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
		self.manifest = self.directory / 'milestones.json'
		self.milestones = {'milestones': [{'id': i, 'title': f'目標{i}', 'description': f'説明{i}'} for i in ['M1', 'M2', 'M3', 'M4', 'M5', 'M6']], 'tickets': {'0001': ['M1', 'M2', 'M3'], '0002': ['M3', 'M1']}}
		self.write_manifest()
		self.parent = self.directory / '0001-parent.md'
		self.child = self.directory / '0002-child.md'
		self.parent.write_text('# 0001 親\n\n状態: 作業中\n進捗: 検証中\n', encoding='utf-8')
		self.child.write_text('# 0002 子 | 検証\n\n親: [0001 親](0001-parent.md)\n状態: 未着手\n進捗: 設計 | 実装待ち\n', encoding='utf-8')

	def write_manifest(self):
		self.manifest.write_text(json.dumps(self.milestones, ensure_ascii=False), encoding='utf-8')

	def test_render(self):
		result = MODULE.render(self.directory)
		self.assertIn('## マイルストーン', result)
		self.assertIn('| M4 | 目標M4 | 説明M4 |', result)
		self.assertIn('| M5 | 目標M5 | 説明M5 |', result)
		self.assertIn('| M6 | 目標M6 | 説明M6 |', result)
		self.assertIn('| ID | M | タイトル | 状態 | 進捗・残作業 | 親 |', result)
		self.assertIn('| [0001](0001-parent.md) | M1/M2/M3 |', result)
		self.assertIn('| [0002](0002-child.md) | M1/M3 | 子 \\| 検証 | 未着手 | 設計 \\| 実装待ち | [0001](0001-parent.md) |', result)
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

	def test_milestone_assignments(self):
		for assignments in ({'0001': ['M1']}, {'0001': ['M1'], '0002': ['Z']}, {'0001': ['M1'], '0002': []}, {'0001': ['M1'], '0002': ['M3', 'M3']}, {'0001': ['M1'], '0002': ['M3'], '0003': ['M2']}, {'0001': ['M1'], '0002': 'M3'}):
			with self.subTest(assignments=assignments):
				self.milestones['tickets'] = assignments
				self.write_manifest()
				with self.assertRaises(ValueError):
					MODULE.render(self.directory)

	def test_milestone_definitions(self):
		self.milestones['milestones'].append(self.milestones['milestones'][0])
		self.write_manifest()
		with self.assertRaises(ValueError):
			MODULE.render(self.directory)
		self.manifest.write_text('{"milestones": [], "tickets": {}, "tickets": {}}', encoding='utf-8')
		with self.assertRaises(ValueError):
			MODULE.render(self.directory)

	def test_check(self):
		command = [sys.executable, str(SCRIPT), '--directory', str(self.directory)]
		self.assertEqual(subprocess.run(command).returncode, 0)
		self.assertEqual(subprocess.run(command + ['--check']).returncode, 0)
		self.milestones['tickets']['0002'] = ['M6']
		self.write_manifest()
		self.assertEqual(subprocess.run(command + ['--check'], capture_output=True).returncode, 1)
		self.assertEqual(subprocess.run(command).returncode, 0)
		self.child.write_text('# 0002 子\n親: [0001 親](0001-parent.md)\n状態: 完了\n進捗: 検証完了\n', encoding='utf-8')
		self.assertEqual(subprocess.run(command + ['--check'], capture_output=True).returncode, 1)
		self.assertEqual(subprocess.run(command).returncode, 0)
		self.assertEqual(subprocess.run(command + ['--check']).returncode, 0)


if __name__ == '__main__':
	unittest.main()
