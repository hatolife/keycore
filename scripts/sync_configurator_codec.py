#!/usr/bin/env python3
"""単一HTMLの通信禁止方針を維持しながら共通Codecを同期する。"""
import argparse
from pathlib import Path


def main():
	parser=argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--check',action='store_true')
	args=parser.parse_args()
	root=Path(__file__).resolve().parents[1]/'configurator'
	codec=(root/'kckm.js').read_text(encoding='utf-8')
	begin='// BEGIN GENERATED KCKM CODEC\n'
	end='// END GENERATED KCKM CODEC\n'
	for path in (root/'index.html',root/'online.html',root/'vial-import.html'):
		text=path.read_text(encoding='utf-8')
		if text.count(begin)!=1 or text.count(end)!=1:
			parser.error(f'invalid generated block: {path}')
		first=text.index(begin)+len(begin)
		last=text.index(end,first)
		expected=text[:first]+codec+text[last:]
		if text==expected:
			continue
		if args.check:
			parser.error(f'outdated generated block: {path}')
		path.write_text(expected,encoding='utf-8',newline='\n')


if __name__=='__main__':
	main()
