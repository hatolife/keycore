"""0133。生成物のスタック初期化関数を抽出し、AN505のメモリに合わせて照合する。"""
from pathlib import Path
import json
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'scripts'))
import check_pico2
import rp2350_stack as stack

# 実機とはSRAMの位置だけが異なる試験用の2枠。起動・コア間通信は試験器で代替する。
RAM = 0x30000000
HOOKS = {'runtime_run_initializers':'guard0', 'runtime_run_per_core_initializers':'guard1',
	'multicore_launch_core1_raw':'launch'}
RELOCATIONS = {'runtime_init':[stack.CORE0], 'multicore_launch_core1':[stack.CORE1,stack.CORE1,stack.CORE0-12]}


def faults(elf, symbols, pages, functions):
	# 生成済みの公開像と逆アセンブル結果のメモリ上の複製で検査する。
	names = ('platform_entry','runtime_init','core1_wrapper','multicore_launch_core1')
	code = {name:stack.assembly(elf,name) for name in names}
	stack.verify(pages,symbols,code)
	checked = 0

	def reject(data=pages, table=symbols, assembly=code):
		nonlocal checked
		try:
			stack.verify(data,table,assembly)
		except ValueError:
			checked += 1
			return
		raise ValueError('Invalid stack setup accepted')

	for name in stack.GUARDED:
		reject(table=[s for s in symbols if not s.endswith(' '+name)])
		reject(table=symbols+[s for s in symbols if s.endswith(' '+name)])
	offsets = list(range(4))
	for name in (stack.GUARD, 'core1_trampoline'):
		start, data = functions[name]
		offsets.extend(range(start-stack.FLASH,start-stack.FLASH+len(data)))
	for name in ('runtime_init','multicore_launch_core1'):
		for pos, op, value in code[name]:
			if op=='.word' and int(value,16) in RELOCATIONS[name]:
				offsets.extend(range(pos-stack.FLASH,pos-stack.FLASH+4))
	for pos in offsets:
		variant = bytearray(pages)
		variant[pos] ^= 1
		reject(data=variant)
	for name in names:
		for n,(_,op,args) in enumerate(code[name]):
			if (name=='platform_entry' and n in (1,3)) or (name!='platform_entry' and op=='bl') or (name=='core1_wrapper' and args=='r0, r1'):
				changed = list(code[name])
				changed[n] = (changed[n][0],'nop','')
				reject(assembly={**code, name:changed})
	if checked!=51:
		raise ValueError(f'Unexpected stack fault coverage: {checked}')
	print(f'M33 SDK stack startup: {checked} malformed settings rejected PASS')


def prepare(run):
	saved = run/'verified'
	report = json.loads((saved/'report.json').read_text())
	edit = report['mode']=='sss44-ram'
	mode = 'integrated' if edit else report['mode']
	actual = check_pico2.verify(run, mode, report['board'], ram=edit)
	if actual!=report:
		raise ValueError('Build report changed')
	uf2 = (saved/'pico_fido.uf2').read_bytes()
	elf = saved/'pico_fido.elf'
	if uf2!=(run/'output/pico_fido.uf2').read_bytes() or elf.read_bytes()!=(run/'output/pico_fido.elf').read_bytes():
		raise ValueError('Build files changed')
	pages = b''.join(uf2[i+32:i+288] for i in range(512,len(uf2),512))
	symbols = subprocess.check_output(['arm-none-eabi-nm','-S',elf], text=True).splitlines()
	functions = stack.functions(symbols,pages)
	faults(elf,symbols,pages,functions)
	for name in stack.GUARDED:
		if name in HOOKS:
			continue
		address, data = functions[name]
		# 変更するのは逆アセンブルで確認した末尾のSRAMリテラルだけ。命令と相対位置は維持する。
		relocations = RELOCATIONS.get(name, [])
		if relocations:
			literals = {a-address for a,op,_ in stack.assembly(elf,name) if op=='.word'}
			updated = bytearray(data)
			found = []
			for offset in sorted(literals):
				value, = struct.unpack_from('<I',data,offset)
				if stack.CORE1<=value<=stack.TOP:
					struct.pack_into('<I',updated,offset,RAM+value-stack.CORE1)
					found.append(value)
			if found!=relocations:
				raise ValueError('Unexpected relocation in '+name)
			data = updated
		Path(name+'.bin').write_bytes(data)
	asm = ['.syntax unified','.thumb']
	link = ['ENTRY(start)', 'SECTIONS {',
		'.text 0x10000000 : { KEEP(*(.vectors)) *(.text*) *(.rodata*) }']
	for name,(address,_) in sorted(functions.items(),key=lambda item:item[1][0]):
		section = '.sdk_'+name
		link.append(f'{section} {address:#x} : {{ KEEP(*({section})) }}')
		asm += [f'.section {section},"ax"',f'.global {name}',f'.type {name},%function','.thumb_func',name+':']
		asm.append('b.w '+HOOKS[name] if name in HOOKS else f'.incbin "{name}.bin"')
	link += ['.data 0x10080000 : { *(.data*) *(.bss*) }',
		'/DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) }','}']
	Path('entry.S').write_text('\n'.join(asm)+'\n')
	Path('test.ld').write_text('\n'.join(link)+'\n')


if __name__=='__main__':
	prepare(Path(sys.argv[1]))
