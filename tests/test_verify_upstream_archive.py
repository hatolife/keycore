#!/usr/bin/env python3
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest

root = Path(__file__).resolve().parent
script = root / 'verify-upstream-archive.py'
if not script.exists():
	script = root.parent / 'scripts' / 'verify-upstream-archive.py'
spec = importlib.util.spec_from_file_location('verify_upstream_archive', script)
audit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(audit)


class TreeTest(unittest.TestCase):
	def test_git_tree(self):
		with tempfile.TemporaryDirectory() as temp:
			p = Path(temp)
			def git(*args):
				return subprocess.check_output(['git', '-C', temp, *args], text=True).strip()
			git('init', '-q')
			(p / 'a').mkdir()
			(p / 'a' / 'file').write_bytes(b'hello\n')
			(p / 'a-file').write_bytes(b'other\n')
			(p / 'exec').write_bytes(b'#!/bin/sh\n')
			(p / 'exec').chmod(0o755)
			(p / 'link').symlink_to('a/file')
			git('add', '.')
			self.assertEqual(audit.tree_hash(p), git('write-tree'))
			(p / 'a' / 'file').write_bytes(b'changed\n')
			self.assertNotEqual(audit.tree_hash(p), git('write-tree'))
			(p / 'a' / 'file').write_bytes(b'hello\n')
			(p / 'ignored').write_bytes(b'marker')
			self.assertNotEqual(audit.tree_hash(p), git('write-tree'))
			self.assertEqual(audit.tree_hash(p, excluded=('ignored',)), git('write-tree'))
			(p / 'ignored').unlink()
			sha = '1' * 40
			git('update-index', '--add', '--cacheinfo', f'160000,{sha},sub')
			self.assertEqual(audit.tree_hash(p, {'sub': sha}), git('write-tree'))
			(p / 'sub').mkdir()
			(p / 'sub' / 'file').write_bytes(b'separate tree')
			self.assertEqual(audit.tree_hash(p, {'sub': sha}), git('write-tree'))


if __name__ == '__main__':
	unittest.main()
