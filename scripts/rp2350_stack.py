"""0133。固定Pico SDKとArm GNUを使う認証評価版のMSPLIM設定を検査する。"""
from pathlib import Path
import re
import shlex
import struct
import subprocess

FLASH = 0x10000000
CORE1 = 0x2007a000
CORE0 = 0x2007e000
TOP = 0x20082000
GUARD = 'runtime_init_per_core_install_stack_guard'
GUARDED = ('runtime_init', 'runtime_run_initializers', GUARD, 'core1_wrapper',
	'runtime_run_per_core_initializers', 'core1_trampoline', 'multicore_launch_core1', 'multicore_launch_core1_raw')


def check_options(commands):
	files = ('runtime_init_stack_guard.c', 'newlib_interface.c', 'multicore.c', 'crt0.S')
	expected = {'PICO_STACK_SIZE':'16384', 'PICO_CORE1_STACK_SIZE':'16384', 'PICO_USE_STACK_GUARDS':'1'}
	for name in files:
		row, = [c for c in commands if Path(c['file']).name == name]
		flags = shlex.split(row['command'])
		for key, value in expected.items():
			found = [f for f in flags if f.partition('=')[0] in ('-D'+key, '-U'+key)]
			if found != ['-D'+key+'='+value]:
				raise ValueError(f'Unexpected stack option for {name}: {key}')
		if any('INIT_PER_CORE_INSTALL_STACK_GUARD' in f for f in flags):
			raise ValueError(f'Unexpected guard override for {name}')


def functions(symbols, pages):
	result = {}
	for name in GUARDED:
		addr, size, kind, _ = next_row(symbols, name)
		start, length = int(addr,16), int(size,16)
		if kind not in ('T','t') or start%2 or length<2 or length%2 or not FLASH<=start<=FLASH+len(pages)-length:
			raise ValueError('Invalid stack initialization location: '+name)
		result[name] = (start, pages[start-FLASH:start-FLASH+length])
	return result


def next_row(symbols, name):
	row, = [line.split() for line in symbols if line.endswith(' '+name)]
	return row


def assembly(elf, name):
	dump = subprocess.check_output(['arm-none-eabi-objdump','-d','--no-show-raw-insn','--disassemble='+name,elf],text=True)
	lines = []
	for line in dump.splitlines():
		match = re.fullmatch(r'\s*([0-9a-f]+):\s+(\S+)\s*(.*)',line)
		if match:
			op = match[2]
			args = match[3].partition('@')[0].strip()
			lines.append((int(match[1],16),op,args))
	return lines


def literal(pages, insn, reg):
	addr,op,args = insn
	m = re.fullmatch(reg+r', \[pc, #([0-9]+)\]',args)
	if op not in ('ldr','ldr.w','ldrcs','ldrcs.w') or not m:
		raise ValueError('Expected PC-relative stack parameter')
	off = ((addr+4)&~3)+int(m[1])-FLASH
	if off<0 or off%4 or off>len(pages)-4:
		raise ValueError('Stack parameter outside image')
	return struct.unpack_from('<I',pages,off)[0]


def verify(pages, symbols, code):
	starts = functions(symbols,pages)
	def addr(name):
		return starts[name][0]
	def call(line,name,operation='bl'):
		return line[1]==operation and line[2]==f'{addr(name):x} <{name}>'
	# この評価版の固定SDKで使う短い関数。MSPLIMへr0を書き込み、呼出し元へ戻る。
	if starts[GUARD][1]!=bytes.fromhex('80f30a887047') or starts['core1_trampoline'][1]!=bytes.fromhex('03bd'):
		raise ValueError('Missing MSPLIM instruction or core1 trampoline')
	entry = code['platform_entry']
	if len(entry)<4 or entry[0][1:]!=('movs','r0, #0') or entry[1][1:]!=('msr','MSPLIM, r0') or \
			literal(pages,entry[2],'r1')!=addr('runtime_init')+1 or entry[3][1:]!=('blx','r1'):
		raise ValueError('Unexpected core0 reset path')
	for init,following in [('runtime_init','runtime_run_initializers'), ('core1_wrapper','runtime_run_per_core_initializers')]:
		lines = code[init]
		index, = [i for i,line in enumerate(lines) if call(line,GUARD)]
		if not 0<index<len(lines)-1 or not call(lines[index+1],following) or \
				any(op not in ('push','ldr','mov') for _,op,_ in lines[:index]):
			raise ValueError('Unexpected guard order: '+init)
		arg = lines[index-1]
		if init=='runtime_init' and literal(pages,arg,'r0')!=CORE0:
			raise ValueError('Wrong core0 guard')
		if init=='core1_wrapper' and arg[1:]!=('mov','r0, r1'):
			raise ValueError('Wrong core1 guard argument')
	# core1の引数は起動先のスタック上でentry、stack_bottom、wrapperの順になる。
	launch = code['multicore_launch_core1']
	loads = [literal(pages,line,line[2].split(',')[0]) for line in launch if '[pc,' in line[2]]
	if loads!=[CORE1,CORE1,0xe000ed00,addr('core1_wrapper')+1,CORE0-12,addr('core1_trampoline')+1] or \
			not any(call(line,'multicore_launch_core1_raw','b.w') for line in launch):
		raise ValueError('Wrong core1 boot parameters')
	if struct.unpack_from('<I',pages)[0]!=TOP:
		raise ValueError('Wrong initial stack pointer')
	return {'core0_msplim':hex(CORE0), 'core1_msplim':hex(CORE1)}


def inspect(elf, pages, symbols):
	code = {n:assembly(elf,n) for n in ('platform_entry','runtime_init','core1_wrapper','multicore_launch_core1')}
	return verify(pages,symbols,code)
