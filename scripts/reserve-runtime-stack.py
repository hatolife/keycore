#!/usr/bin/env python3
"""RP2040・Pico 2の認証構成向けに、独立した評価用スタック領域を予約する。"""
import argparse
from pathlib import Path
import sys


def reserve(source, pico2=False):
	# 固定SDKの領域定義だけを変更し、既存のFlash予約とシンボル定義を維持する。
	# RP2350では512KiBの主RAM末尾24KiBとscratchの8KiBを利用する。
	main_kib = 512 if pico2 else 256
	top = 0x20000000 + main_kib*1024
	core0_kib = 16 if pico2 else 8
	core0 = top+8192-core0_kib*1024
	heap = core0-16384
	regions = (
		(f'RAM(rwx) : ORIGIN =  0x20000000, LENGTH = {main_kib}k',f'RAM(rwx) : ORIGIN =  0x20000000, LENGTH = {main_kib-8-core0_kib}k'),
		(f'SCRATCH_X(rwx) : ORIGIN = {top:#x}, LENGTH = 4k',f'SCRATCH_X(rwx) : ORIGIN = {heap:#x}, LENGTH = 16k'),
		(f'SCRATCH_Y(rwx) : ORIGIN = {top+4096:#x}, LENGTH = 4k',f'SCRATCH_Y(rwx) : ORIGIN = {core0:#x}, LENGTH = {core0_kib}k'),
	)
	for old,new in regions:
		if source.count(old)!=1:
			raise ValueError('Unexpected Pico SDK RAM layout')
		source = source.replace(old,new,1)
	for symbol in ('__StackOneBottom','__StackOneTop','__StackBottom','__StackTop','__HeapLimit','__end__','__scratch_x_end__','__scratch_y_end__'):
		if symbol not in source:
			raise ValueError('Missing linker symbol: '+symbol)
	return source+f'''
/* KeyCore runtime stack evaluation: no Flash boundary changes. */
ASSERT(__HeapLimit == {heap:#x} && __end__ <= __HeapLimit, "KeyCore heap layout invalid")
ASSERT(__StackOneBottom == {heap:#x} && __StackOneTop == {core0:#x}, "KeyCore core1 stack must reserve 16KiB")
ASSERT(__StackBottom == {core0:#x} && __StackTop == {top+8192:#x}, "KeyCore core0 stack must reserve {core0_kib}KiB")
ASSERT(__scratch_x_end__ <= __StackOneBottom && __scratch_y_end__ <= __StackBottom, "KeyCore stack overlaps scratch sections")
'''


def main():
	p=argparse.ArgumentParser(description=__doc__)
	p.add_argument('source',type=Path)
	p.add_argument('output',type=Path)
	p.add_argument('--pico2',action='store_true')
	a=p.parse_args()
	try:
		result=reserve(a.source.read_text(encoding='utf-8'),a.pico2)
		with a.output.open('x',encoding='utf-8') as f:
			f.write(result)
	except (OSError,ValueError) as e:
		print(e,file=sys.stderr)
		return 1
	return 0


if __name__=='__main__':
	sys.exit(main())
