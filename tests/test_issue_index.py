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

	def tree(self):
		return MODULE.render(self.directory).split('## 未完了チケットの親子関係\n', 1)[1].split('## マイルストーン', 1)[0]

	def test_open_tree(self):
		tree = self.tree()
		self.assertIn('0001 [M1/M2/M3 / 作業中] 親\n└─ 0002 [M1/M3 / 未着手] 子 | 検証\n', tree)
		self.child.write_text('# 0002 子\n親: [0001 親](0001-parent.md)\n状態: 完了\n進捗: 完了\n', encoding='utf-8')
		self.assertNotIn('0002 [', self.tree())
		self.parent.write_text('# 0001 親\n状態: 完了\n進捗: 完了\n', encoding='utf-8')
		self.assertIn('未完了チケットはありません。', self.tree())
		self.assertIn('| [0002](0002-child.md) |', MODULE.render(self.directory))

	def test_open_tree_completed_ancestors(self):
		self.parent.write_text('# 0001 親\n状態: 完了\n進捗: 完了\n', encoding='utf-8')
		for issue_id, name, parent, state in [('0003', 'grandchild', '0002-child', '完了'), ('0004', 'leaf', '0003-grandchild', '作業中'), ('0005', 'sibling', '0002-child', '未着手'), ('0006', 'deep', '0004-leaf', '未着手'), ('0007', 'root', '0001-parent', '作業中')]:
			self.milestones['tickets'][issue_id] = ['M4']
			(self.directory / f'{issue_id}-{name}.md').write_text(f'# {issue_id} {name}\n親: [{parent[:4]}]({parent}.md)\n状態: {state}\n進捗: 検証\n', encoding='utf-8')
		self.write_manifest()
		tree = self.tree()
		self.assertIn('0002 [M1/M3 / 未着手] 子 | 検証\n├─ 0004 [M4 / 作業中] leaf\n│  └─ 0006 [M4 / 未着手] deep\n└─ 0005 [M4 / 未着手] sibling\n0007 [M4 / 作業中] root\n', tree)
		for issue_id in ('0001', '0003'):
			self.assertNotIn(issue_id+' [', tree)
		for issue_id in ('0002', '0004', '0005', '0006', '0007'):
			self.assertEqual(tree.count(issue_id+' ['), 1)

	def test_open_tree_milestone_root_order(self):
		self.parent.write_text('# 0001 M4親\n状態: 作業中\n進捗: 検証中\n', encoding='utf-8')
		self.child.write_text('# 0002 M3親\n状態: 作業中\n進捗: 検証中\n', encoding='utf-8')
		self.milestones['tickets'] = {'0001': ['M4'], '0002': ['M3'], '0003': ['M4'], '0004': ['M4']}
		for issue_id in ('0003', '0004'):
			(self.directory / f'{issue_id}-child.md').write_text(f'# {issue_id} 子\n親: [0001](0001-parent.md)\n状態: 未着手\n進捗: 検証\n', encoding='utf-8')
		self.write_manifest()
		tree = self.tree()
		self.assertIn('0002 [M3 / 作業中] M3親\n0001 [M4 / 作業中] M4親\n├─ 0003 [M4 / 未着手] 子\n└─ 0004 [M4 / 未着手] 子\n', tree)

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
