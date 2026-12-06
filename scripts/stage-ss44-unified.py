#!/usr/bin/env python3
"""SS44共通UF2の起動分岐を隔離ステージに追加する。"""
import argparse
from pathlib import Path

def stage(root):
	if (root/'.git').exists() or (root/'pico-keys-sdk/.git').exists():
		raise ValueError('refuse to modify upstream checkout')
	main = root/'pico-keys-sdk/src/main.c'
	text = main.read_text()
	anchor = '    board_init();\n    stdio_init_all();'
	declaration = 'extern int rescue_migrate_keydev(void);'
	if text.count(anchor) != 1 or text.count(declaration) != 1 or 'keycore_ss44_boot_role' in text:
		raise ValueError('unexpected SS44 boot role anchor')
	text = text.replace(declaration, declaration+'\n#ifdef KEYCORE_SS44_UNIFIED\nextern void keycore_ss44_boot_role(void);\n#endif', 1)
	text = text.replace(anchor, '''    board_init();
#ifdef KEYCORE_SS44_UNIFIED
    keycore_ss44_boot_role();
#endif
    stdio_init_all();''', 1)
	# 認証・Flash・USB初期化前の分岐であることを検査する。
	if text.index('keycore_ss44_boot_role();') > text.index('    random_init();'):
		raise ValueError('SS44 role selection must precede authentication initialization')
	main.write_text(text)

if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('stage', type=Path)
	stage(parser.parse_args().stage)
