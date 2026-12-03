#!/usr/bin/env python3
"""固定上流の製品パッチ済みbutton_waitをホストで検証する。"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(os.environ.get('PICO_FIDO_DIR'), 'pinned Pico Fido source required')
class ProductPresenceTest(unittest.TestCase):
	def test_button_wait(self):
		self.check_button_wait('minimal')

	def test_integrated_button_wait(self):
		self.check_button_wait('integrated')

	def check_button_wait(self, mode):
		with tempfile.TemporaryDirectory() as temp:
			root = Path(temp)
			stage = root / 'product'
			subprocess.run([sys.executable, str(ROOT/'scripts/prepare-firmware.py'), os.environ['PICO_FIDO_DIR'], str(stage), mode], check=True)
			text = (stage/'pico-keys-sdk/src/button.c').read_text()
			# 実機依存の周辺処理だけを代替し、製品パッチ後の関数本体を変更せずコンパイルする。
			start = text.index('int button_wait(void) {')
			end = text.index('\n}\n', start)+3
			fixture = (ROOT/'tests/product_presence_fixture.c').read_text()
			self.assertEqual(fixture.count('/* PRODUCT_BUTTON_WAIT */'), 1)
			source = root/'presence.c'
			source.write_text(fixture.replace('/* PRODUCT_BUTTON_WAIT */', text[start:end]), encoding='utf-8')
			for compiler in ('gcc','clang'):
				with self.subTest(compiler=compiler):
					self.assertIsNotNone(shutil.which(compiler))
					exe = root/compiler
					flags = ['-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-fno-omit-frame-pointer','-fno-pie']
					include = '-I'+str(ROOT/'keycore/auth')
					if mode == 'integrated':
						cxx = {'gcc':'g++','clang':'clang++'}[compiler]
						self.assertIsNotNone(shutil.which(cxx))
						obj = root/(compiler+'.o')
						subprocess.run([compiler,'-std=c11',*flags,include,'-DKEYCORE_TEST_INTEGRATED','-c',str(source),'-o',str(obj)], check=True)
						subprocess.run([cxx,'-std=c++14',*flags,'-no-pie','-I'+str(ROOT/'tests/fake'),str(obj),str(ROOT/'tests/product_presence_usb_fixture.cpp'),str(ROOT/'keycore/auth/physical_presence_bridge.cpp'),'-o',str(exe)], check=True)
					else:
						subprocess.run([compiler,'-std=c11',*flags,'-no-pie',include,str(source),'-o',str(exe)], check=True)
					subprocess.run([str(exe)], check=True, timeout=10)


if __name__ == '__main__':
	unittest.main()
