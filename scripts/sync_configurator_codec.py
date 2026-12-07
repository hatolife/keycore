#!/usr/bin/env python3
"""単一HTMLの通信禁止方針を維持しながら共通Codec・キー配置を同期する。"""
import argparse
from pathlib import Path


def main():
	parser=argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--check',action='store_true')
	args=parser.parse_args()
	root=Path(__file__).resolve().parents[1]/'configurator'
	for source,marker,names in (
		('kckm.js','KCKM CODEC',('index.html','online.html','vial-import.html')),
		('kctd.js','KCTD CODEC',('online.html',)),
		('kcix.js','KCIX CODEC',('vial-import.html',)),
		('key_layout.js','KEY LAYOUT',('index.html','online.html')),
	):
		code=(root/source).read_text(encoding='utf-8')
		begin=f'// BEGIN GENERATED {marker}\n'
		end=f'// END GENERATED {marker}\n'
		for name in names:
			path=root/name
			text=path.read_text(encoding='utf-8')
			if text.count(begin)!=1 or text.count(end)!=1 or text.index(end)<text.index(begin):
				parser.error(f'invalid generated block: {path} ({marker})')
			first=text.index(begin)+len(begin)
			last=text.index(end,first)
			expected=text[:first]+code+text[last:]
			if text==expected:
				continue
			if args.check:
				parser.error(f'outdated generated block: {path} ({marker})')
			path.write_text(expected,encoding='utf-8',newline='\n')


if __name__=='__main__':
	main()
