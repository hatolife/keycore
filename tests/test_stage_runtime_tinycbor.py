from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parents[1] / 'scripts/stage-runtime-tinycbor.py'
MODULE = runpy.run_path(str(SCRIPT))
SOURCE = '\n'.join(old for old,_ in MODULE['TINYCBOR_PATCHES'])+'\n'


class StageRuntimeTinycborTest(unittest.TestCase):
	def test_patch(self):
		result = MODULE['patch_tinycbor_dup'](SOURCE)
		for _,new in MODULE['TINYCBOR_PATCHES']:
			self.assertIn(new,result)
		self.assertNotIn('tmpbuf = cbor_malloc(',result)
		with self.assertRaises(ValueError):
			MODULE['patch_tinycbor_dup'](result)

	def test_cli(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			path = root/MODULE['TINYCBOR_DUP']
			path.parent.mkdir(parents=True)
			other = root/'CMakeLists.txt'
			other.write_text('unchanged\n',encoding='utf-8')
			cmd = [sys.executable,str(SCRIPT),str(root)]
			self.assertNotEqual(subprocess.run(cmd,capture_output=True).returncode,0)
			path.write_text(SOURCE,encoding='utf-8')
			subprocess.run(cmd,check=True,capture_output=True)
			result = path.read_text(encoding='utf-8')
			self.assertEqual(result,MODULE['patch_tinycbor_dup'](SOURCE))
			self.assertNotEqual(subprocess.run(cmd,capture_output=True).returncode,0)
			self.assertEqual(path.read_text(encoding='utf-8'),result)
			self.assertEqual(other.read_text(encoding='utf-8'),'unchanged\n')

	def test_mismatch_no_write(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			path = root/MODULE['TINYCBOR_DUP']
			path.parent.mkdir(parents=True)
			for old,_ in MODULE['TINYCBOR_PATCHES']:
				for replacement in ('unexpected',old+'\n'+old):
					with self.subTest(old=old,replacement=replacement):
						text = SOURCE.replace(old,replacement,1)
						path.write_text(text,encoding='utf-8')
						self.assertNotEqual(subprocess.run([sys.executable,str(SCRIPT),str(root)],capture_output=True).returncode,0)
						self.assertEqual(path.read_text(encoding='utf-8'),text)


if __name__=='__main__':
	unittest.main()
