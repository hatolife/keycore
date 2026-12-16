"""RP2040固有の旧評価指定を現行の通常ビルドに読み替えない。"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


class FrozenEvaluation(unittest.TestCase):
	def setUp(self):
		tmp = tempfile.TemporaryDirectory()
		self.addCleanup(tmp.cleanup)
		self.root = Path(tmp.name)
		(self.root/'scripts').mkdir()
		for script in ('build-auth.sh', 'build-ss44-initial.sh', 'build-ss44-m4.sh'):
			shutil.copyfile(ROOT/'scripts'/script, self.root/'scripts'/script)

	def build(self, name, *args, **env):
		res = subprocess.run(['sh', 'scripts/'+name+'.sh', *args], cwd=self.root,
			env={'PATH': os.environ['PATH'], **env}, capture_output=True, text=True, timeout=10)
		self.assertFalse((self.root/'build').exists())
		return res

	def test_frozen_flags_do_not_create_outputs(self):
		for flag,value in [('KEYCORE_RUNTIME_MEMORY_EVALUATION','1'),
				('KEYCORE_RUNTIME_HEAP_BUDGET_BYTES','0'), ('KEYCORE_ENTROPY_EXPERIMENTAL_ROSC','1')]:
			for name,args in [('build-ss44-initial',[]),('build-ss44-m4',[]),('build-auth',['integrated'])]:
				with self.subTest(name=name,flag=flag):
					res = self.build(name, *args, **{flag:value})
					self.assertEqual(res.returncode,2,res.stderr)
					self.assertIn('frozen (0118)', res.stderr)

	def test_pico_ncm_dependency_is_not_a_standalone_option(self):
		env = dict(KEYCORE_MANAGER_NCM_PREVIEW='1', KEYCORE_ENTROPY_EXPERIMENTAL_ROSC='1')
		for mode in ('minimal', 'baseline'):
			res = self.build('build-auth', mode, **env)
			self.assertEqual(res.returncode,2,res.stderr)
			self.assertIn('frozen (0118)',res.stderr)
		res = self.build('build-auth', 'integrated', **env, KEYCORE_RESERVE_KEYMAP_FLASH='1')
		self.assertIn('frozen (0118)',res.stderr)
		# 有効な組合せだけが依存チェックに到達する。上流checkoutは使わない。
		res = self.build('build-auth', 'integrated', **env)
		self.assertNotEqual(res.returncode,0)
		self.assertIn('Set PICO_FIDO_DIR',res.stderr)


if __name__ == '__main__':
	unittest.main()
