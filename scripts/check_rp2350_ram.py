#!/usr/bin/env python3
"""Pico SDKのnm出力から両コアの予約とヒープ範囲を検査する。"""
import argparse
from pathlib import Path
import re

SYMBOLS = ('__end__', '__HeapLimit', '__StackBottom', '__StackTop', '__StackOneBottom', '__StackOneTop')


def check(lines, minimum):
	values = {}
	for line in lines:
		fields = line.split()
		if not fields or fields[-1] not in SYMBOLS:
			continue
		name = fields[-1]
		if name in values or len(fields) != 3 or fields[1] not in ('A','B','D','N','R','T') or not re.fullmatch(r'[0-9a-fA-F]{8}', fields[0]):
			raise ValueError(f'不正なシンボル: {name}')
		values[name] = int(fields[0], 16)
	missing = set(SYMBOLS) - values.keys()
	if missing:
		raise ValueError(f'未定義: {sorted(missing)}')
	if len(minimum) != 3 or any(n <= 0 for n in minimum):
		raise ValueError('各領域の必要バイト数は正数で指定してください。')
	areas = []
	for i, name in enumerate(('heap', 'core0', 'core1')):
		start, end = (values[k] for k in SYMBOLS[i*2:i*2+2])
		if not 0x20000000 <= start < end <= 0x20082000 or end - start < minimum[i]:
			raise ValueError(f'{name}: SRAM範囲外または容量不足')
		if i and (start % 8 or end % 8):
			raise ValueError(f'{name}: スタック境界が8バイト未整列')
		for low, high, other in areas:
			if low < end and start < high:
				raise ValueError(f'{name} と {other} が重複')
		areas.append((start, end, name))
	return {name: end - start for start, end, name in areas}


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('nm', type=Path)
	parser.add_argument('--minimum', required=True, type=int, nargs=3, metavar=('HEAP', 'CORE0', 'CORE1'))
	args = parser.parse_args()
	try:
		with args.nm.open(encoding='utf-8') as lines:
			print(check(lines, args.minimum))
	except (OSError, ValueError) as error:
		parser.error(str(error))


if __name__ == '__main__':
	main()
