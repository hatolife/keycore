import importlib.util
import os
import subprocess
import tempfile
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location('stack', ROOT / 'scripts/reserve-runtime-stack.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)

SOURCE = '''MEMORY
{
    FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 0xf4000
    RAM(rwx) : ORIGIN =  0x20000000, LENGTH = 256k
    SCRATCH_X(rwx) : ORIGIN = 0x20040000, LENGTH = 4k
    SCRATCH_Y(rwx) : ORIGIN = 0x20041000, LENGTH = 4k
}
__StackOneBottom __StackOneTop __StackBottom __StackTop __HeapLimit __end__ __scratch_x_end__ __scratch_y_end__
'''


class StackReservationTest(unittest.TestCase):
	def test_reserve(self):
		result=MODULE.reserve(SOURCE)
		self.assertIn('FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 0xf4000',result)
		self.assertIn('RAM(rwx) : ORIGIN =  0x20000000, LENGTH = 240k',result)
		self.assertIn('SCRATCH_X(rwx) : ORIGIN = 0x2003c000, LENGTH = 16k',result)
		self.assertIn('SCRATCH_Y(rwx) : ORIGIN = 0x20040000, LENGTH = 8k',result)
		self.assertIn('ASSERT(__StackOneBottom == 0x2003c000',result)
		self.assertIn('ASSERT(__StackBottom == 0x20040000',result)
		self.assertIn('ASSERT(__scratch_x_end__ <= __StackOneBottom',result)

	def test_pico2(self):
		source=SOURCE.replace('256k','512k').replace('0x20040000','0x20080000').replace('0x20041000','0x20081000')
		result=MODULE.reserve(source,pico2=True)
		self.assertIn('LENGTH = 488k',result)
		self.assertIn('SCRATCH_Y(rwx) : ORIGIN = 0x2007e000, LENGTH = 16k',result)
		self.assertIn('ASSERT(__StackOneBottom == 0x2007a000',result)
		self.assertIn('ASSERT(__StackBottom == 0x2007e000 && __StackTop == 0x20082000',result)
		with self.assertRaises(ValueError): MODULE.reserve(SOURCE,pico2=True)
		with self.assertRaises(ValueError): MODULE.reserve(source)

	def test_reject(self):
		for text in (SOURCE.replace('256k','255k'),SOURCE+SOURCE,SOURCE.replace('__StackBottom','other'),MODULE.reserve(SOURCE)):
			with self.assertRaises(ValueError):
				MODULE.reserve(text)

	def test_compact_build_requires_stack(self):
		# 固定依存がない環境でも、危険な組合せは依存取得・生成前に拒否する。
		env = {k:v for k,v in os.environ.items() if not k.startswith(('KEYCORE_', 'PICO_'))}
		env.update(KEYCORE_SS44_NKRO_PREVIEW='1', KEYCORE_SS44_COMBO_MACRO_PREVIEW='1', KEYCORE_SS44_ONE_SHOT_OVERRIDE_PREVIEW='1', KEYCORE_SS44_COMPACT_HISTORY_PREVIEW='1')
		for value in (None, '0', '2'):
			with self.subTest(value=value):
				options = dict(env)
				if value is not None: options['KEYCORE_RUNTIME_STACK_EVALUATION'] = value
				r = subprocess.run(['sh', str(ROOT/'scripts/build-ss44-initial.sh')], env=options, capture_output=True, text=True)
				self.assertEqual(r.returncode, 2, r.stdout+r.stderr)
				if value != '2': self.assertIn('Compact history requires extended runtime stacks', r.stderr)
		# M4入口は拡張スタックを選択し、固定依存確認まで進む。
		r = subprocess.run(['sh', str(ROOT/'scripts/build-ss44-m4.sh')], env=env, capture_output=True, text=True)
		self.assertNotEqual(r.returncode, 0)
		self.assertIn('Set PICO_FIDO_DIR', r.stderr)
		# 旧構成の入口は従来どおり独立スタックを要求しない。
		env['KEYCORE_SS44_COMPACT_HISTORY_PREVIEW'] = '0'
		r = subprocess.run(['sh', str(ROOT/'scripts/build-ss44-initial.sh')], env=env, capture_output=True, text=True)
		self.assertNotEqual(r.returncode, 0)
		self.assertIn('Set PICO_FIDO_DIR', r.stderr)

	def test_compact_cmake_requires_linker(self):
		# CMakeを直接使う場合も、未指定または存在しないリンカーでは構成しない。
		with tempfile.TemporaryDirectory() as tmp:
			script = Path(tmp)/'check.cmake'
			script.write_text(f'cmake_minimum_required(VERSION 3.17)\nset(KEYCORE_ROOT "{ROOT}/keycore")\ninclude("{ROOT}/keyboards/ss44/keycore-board.cmake")\n', encoding='utf-8')
			default = Path(tmp)/'default.ld'
			default.write_text(SOURCE, encoding='utf-8')
			for linker in ('', str(Path(tmp)/'missing.ld'), str(default)):
				with self.subTest(linker=linker):
					r = subprocess.run(['cmake', '-DKEYCORE_SS44_COMPACT_HISTORY_PREVIEW=ON', '-DKEYCORE_RUNTIME_LINKER='+linker, '-P', str(script)], capture_output=True, text=True)
					self.assertNotEqual(r.returncode, 0)
					self.assertIn('Compact history requires extended runtime stack linker', r.stderr)
			generated = Path(tmp)/'stack.ld'
			generated.write_text(MODULE.reserve(SOURCE), encoding='utf-8')
			r = subprocess.run(['cmake', '-DKEYCORE_SS44_COMPACT_HISTORY_PREVIEW=ON', '-DKEYCORE_RUNTIME_LINKER='+str(generated), '-P', str(script)], capture_output=True, text=True)
			self.assertEqual(r.returncode, 0, r.stdout+r.stderr)
			r = subprocess.run(['cmake', '-P', str(script)], capture_output=True, text=True)
			self.assertEqual(r.returncode, 0, r.stdout+r.stderr)


if __name__=='__main__':
	unittest.main()
