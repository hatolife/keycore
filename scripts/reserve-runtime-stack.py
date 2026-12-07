#!/usr/bin/env python3
"""RP2040の認証・管理複合構成向けに、独立した評価用スタック領域を予約する。"""
import argparse
from pathlib import Path
import sys


def reserve(source):
	# 固定SDKの領域定義だけを変更し、既存のFlash予約とシンボル定義を維持する。
	regions = (
		('RAM(rwx) : ORIGIN =  0x20000000, LENGTH = 256k','RAM(rwx) : ORIGIN =  0x20000000, LENGTH = 240k'),
		('SCRATCH_X(rwx) : ORIGIN = 0x20040000, LENGTH = 4k','SCRATCH_X(rwx) : ORIGIN = 0x2003c000, LENGTH = 16k'),
		('SCRATCH_Y(rwx) : ORIGIN = 0x20041000, LENGTH = 4k','SCRATCH_Y(rwx) : ORIGIN = 0x20040000, LENGTH = 8k'),
	)
	for old,new in regions:
		if source.count(old)!=1:
			raise ValueError('Unexpected Pico SDK RAM layout')
		source = source.replace(old,new,1)
	for symbol in ('__StackOneBottom','__StackOneTop','__StackBottom','__StackTop','__HeapLimit','__end__','__scratch_x_end__','__scratch_y_end__'):
		if symbol not in source:
			raise ValueError('Missing linker symbol: '+symbol)
	return source+'''
/* KeyCore runtime stack evaluation: no Flash boundary changes. */
ASSERT(__HeapLimit == 0x2003c000 && __end__ <= __HeapLimit, "KeyCore heap layout invalid")
ASSERT(__StackOneBottom == 0x2003c000 && __StackOneTop == 0x20040000, "KeyCore core1 stack must reserve 16KiB")
ASSERT(__StackBottom == 0x20040000 && __StackTop == 0x20042000, "KeyCore core0 stack must reserve 8KiB")
ASSERT(__scratch_x_end__ <= __StackOneBottom && __scratch_y_end__ <= __StackBottom, "KeyCore stack overlaps scratch sections")
'''


def main():
	p=argparse.ArgumentParser(description=__doc__)
	p.add_argument('source',type=Path)
	p.add_argument('output',type=Path)
	a=p.parse_args()
	try:
		result=reserve(a.source.read_text(encoding='utf-8'))
		with a.output.open('x',encoding='utf-8') as f:
			f.write(result)
	except (OSError,ValueError) as e:
		print(e,file=sys.stderr)
		return 1
	return 0


if __name__=='__main__':
	sys.exit(main())
