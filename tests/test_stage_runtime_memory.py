import importlib.util
import os
from pathlib import Path
import runpy
import shlex
import subprocess
import tempfile
import unittest

SPEC = importlib.util.spec_from_file_location('runtime', Path(__file__).resolve().parents[1] / 'scripts/stage-runtime-memory.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)
SOURCES = {
	'pico-keys-sdk/src/main.c': 'extern int rescue_migrate_keydev(void);\n    serial_init();\n        button_task();\n',
	'pico-keys-sdk/src/usb/usb.c': 'void card_init_core1(void) {\n    low_flash_init_core1();\n}\n',
	'src/fido/cbor.c': 'void *cbor_thread(void *arg);\n        flag = EV_EXEC_FINISHED;\n',
	'pico-keys-sdk/src/apdu.c': 'void *apdu_thread(void *arg) {\n        finished_data_size = apdu_next();\n',
	'CMakeLists.txt': 'if(KEYCORE_RUNTIME_LINKER)\n    target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/platform/rp2040/runtime_newlib_lock.c")\n    target_link_options(pico_fido PRIVATE -Wl,--wrap=__malloc_lock,--wrap=__malloc_unlock)\nendif()\n',
}

SOURCES[MODULE.TINYCBOR_DUP] = '\n'.join(old for old,_ in MODULE.TINYCBOR_PATCHES)+'\n'

for name, allocations in MODULE.RECOVERABLE_CALLOC.items():
	SOURCES[name] = SOURCES.get(name, '')+'#include "picokeys.h"\n'+'\n'.join(allocations)+'\n'


class StageRuntimeMemoryTest(unittest.TestCase):
	def fixture(self, root, changes=None):
		files = dict(SOURCES)
		files.update(changes or {})
		for name, text in files.items():
			path = root/name
			path.parent.mkdir(parents=True,exist_ok=True)
			path.write_text(text)
		return files

	def test_hooks(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			self.fixture(root)
			MODULE.stage(root)
			self.assertIn('keycore_runtime_memory_begin();\n    serial_init();',(root/'pico-keys-sdk/src/main.c').read_text())
			self.assertIn('button_task();\n        keycore_runtime_memory_sample();',(root/'pico-keys-sdk/src/main.c').read_text())
			self.assertIn('keycore_runtime_memory_begin();\n    low_flash_init_core1();',(root/'pico-keys-sdk/src/usb/usb.c').read_text())
			self.assertIn('keycore_runtime_memory_sample();\n        flag = EV_EXEC_FINISHED;',(root/'src/fido/cbor.c').read_text())
			self.assertIn('finished_data_size = apdu_next();\n        keycore_runtime_memory_sample();',(root/'pico-keys-sdk/src/apdu.c').read_text())
			self.assertIn('target_link_options(pico_fido PRIVATE -Wl,--wrap=_sbrk)',(root/'CMakeLists.txt').read_text())
			self.assertEqual((root/'CMakeLists.txt').read_text().count('--wrap=__malloc_lock'),1)
			for name, allocations in MODULE.RECOVERABLE_CALLOC.items():
				text = (root/name).read_text()
				for old in allocations:
					self.assertIn(old.replace('calloc(', 'keycore_runtime_try_calloc('), text)
					self.assertNotIn(old, text)
				self.assertEqual(text.count('keycore_runtime_try_calloc('), len(allocations)+1)
			dup = (root/MODULE.TINYCBOR_DUP).read_text()
			for _,new in MODULE.TINYCBOR_PATCHES:
				self.assertIn(new, dup)
			self.assertNotIn('tmpbuf = cbor_malloc(', dup)
			self.assertIn('KEYCORE_RUNTIME_HEAP_BUDGET_BYTES=${KEYCORE_RUNTIME_HEAP_BUDGET_BYTES}',(root/'CMakeLists.txt').read_text())
			with self.assertRaises(ValueError):
				MODULE.stage(root)

	def test_tinycbor_mismatch_no_partial_changes(self):
		for old,_ in MODULE.TINYCBOR_PATCHES:
			for replacement in ('unexpected', old+'\n'+old):
				with self.subTest(old=old,replacement=replacement), tempfile.TemporaryDirectory() as tmp:
					root = Path(tmp)
					files = self.fixture(root,{MODULE.TINYCBOR_DUP:SOURCES[MODULE.TINYCBOR_DUP].replace(old,replacement,1)})
					with self.assertRaises(ValueError):
						MODULE.stage(root)
					for name,text in files.items():
						self.assertEqual((root/name).read_text(),text)

	@unittest.skipUnless(os.environ.get('PICO_FIDO_DIR'), 'set PICO_FIDO_DIR to the pinned public upstream')
	def test_pinned_tinycbor_allocation(self):
		# 固定版の実パーサーとステージ済み文字列複製をローカルで結合する。
		repo = Path(__file__).resolve().parents[1]
		tinycbor = Path(os.environ['PICO_FIDO_DIR']).resolve()/'pico-keys-sdk/third-party/tinycbor'
		tree_hash = runpy.run_path(str(repo/'scripts/verify-upstream-archive.py'))['tree_hash']
		self.assertEqual(tree_hash(tinycbor,excluded=('.picokeys_dep_source',)), 'a4720202b3cf8769b4d7cfaaacdcced89f19e2d4')
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			source = tinycbor/'src'
			self.fixture(root,{MODULE.TINYCBOR_DUP:(source/'cborparser_dup_string.c').read_text(encoding='utf-8')})
			MODULE.stage(root)
			exe = root/'tinycbor-test'
			cc = shlex.split(os.environ.get('CC','cc'))
			subprocess.run(cc+['-std=c99','-g','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie','-no-pie','-I'+str(source),str(source/'cborparser.c'),str(root/MODULE.TINYCBOR_DUP),str(repo/'tests/tinycbor_runtime_oom.c'),'-o',str(exe)],check=True)
			subprocess.run([str(exe)],check=True,timeout=10)

	def test_tinycbor_host_only(self):
		with tempfile.TemporaryDirectory() as tmp:
			root = Path(tmp)
			files = self.fixture(root)
			cmd = [os.sys.executable,str(SPEC.origin),str(root),'--tinycbor-only']
			subprocess.run(cmd,check=True,capture_output=True)
			for name,text in files.items():
				expected = MODULE.patch_tinycbor_dup(text) if name==MODULE.TINYCBOR_DUP else text
				self.assertEqual((root/name).read_text(),expected)
			self.assertNotEqual(subprocess.run(cmd,capture_output=True).returncode,0)
			self.assertEqual((root/MODULE.TINYCBOR_DUP).read_text(),MODULE.patch_tinycbor_dup(files[MODULE.TINYCBOR_DUP]))

	def test_invalid_no_partial_changes(self):
		for changes in ({'src/fido/cbor.c':'unexpected'}, {'src/fido/credential.c':'unexpected'}, {'CMakeLists.txt':'unexpected'}, {'CMakeLists.txt':'if(KEYCORE_RUNTIME_LINKER)\nendif()\n'}, {'pico-keys-sdk/src/main.c':SOURCES['pico-keys-sdk/src/main.c']+'    serial_init();'}):
			with tempfile.TemporaryDirectory() as tmp:
				root = Path(tmp)
				files = self.fixture(root,changes)
				with self.assertRaises(ValueError):
					MODULE.stage(root)
				for name,text in files.items():
					self.assertEqual((root/name).read_text(),text)


if __name__=='__main__':
	unittest.main()
