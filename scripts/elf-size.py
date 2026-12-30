#!/usr/bin/env python3
import argparse
import importlib
import json
from pathlib import Path
import struct
import sys

RAM_BASE = 0x20000000
RAM_END = 0x20042000
PICO2_RAM_END = 0x20082000
FLASH_BASE = 0x10000000
FLASH_END = 0x10200000
PICO2_FIRMWARE_END = 0x10100000


def union_size(ranges):
	# 重複したアドレス範囲を二重計上しない。
	end = total = 0
	for start, stop in sorted(ranges):
		if stop > end:
			total += stop - max(start, end)
			end = stop
	return total


# 固定版Pico SDKのリンカーが定義する境界だけを扱う。
LINKER_SYMBOLS = ('__end__', '__HeapLimit', '__StackBottom', '__StackTop', '__StackOneBottom', '__StackOneTop')


def linker_symbols(data, sections, pools=None):
	result = {}
	for _, typ, _, _, offset, size, link, _, _, entsize in sections:
		if typ != 2:
			continue
		if entsize != 16 or size % entsize or offset+size > len(data) or not 0 < link < len(sections):
			raise ValueError('Invalid ELF symbol table')
		_, string_type, _, _, start, length, *_ = sections[link]
		if string_type != 3 or start+length > len(data):
			raise ValueError('Invalid ELF symbol strings')
		strings = data[start:start+length]
		for pos in range(offset, offset+size, entsize):
			name, value, length_bytes, info, _, section = struct.unpack_from('<IIIBBH', data, pos)
			if not section:
				continue
			if name >= length:
				raise ValueError('Invalid ELF symbol name')
			end = strings.find(b'\0', name)
			if end < 0:
				raise ValueError('Invalid ELF symbol name')
			key = strings[name:end].decode('ascii','replace')
			if key in LINKER_SYMBOLS:
				if key in result and result[key] != value:
					raise ValueError('Conflicting ELF linker symbol')
				result[key] = value
			if pools is not None and (key == 'ram_heap' or key == 'lwip_stats' or (key.startswith('memp_memory_') and key.endswith('_base'))):
				record = (value, length_bytes, info & 15, section)
				if key in pools and pools[key] != record:
					raise ValueError('Conflicting lwIP object symbol: '+key)
				pools[key] = record
	return result


def lwip_pool_report(symbols, sections):
	# 独立した固定プールとヒープの実リンク済み領域のみを集計する。
	pool_names = sorted(name for name in symbols if name.startswith('memp_memory_') and name.endswith('_base'))
	names = list(pool_names)
	if 'ram_heap' in symbols and (names or 'lwip_stats' in symbols):
		names.append('ram_heap')
	objects, ranges = [], []
	for name in names:
		address, size, kind, section = symbols[name]
		if kind != 1 or not size or not 0 < section < len(sections):
			raise ValueError('Invalid lwIP backing object: '+name)
		_, typ, flags, start, _, length, *_ = sections[section]
		end = address+size
		if typ not in (1,8) or flags & 3 != 3 or not (RAM_BASE <= start <= address < end <= start+length <= RAM_END):
			raise ValueError('lwIP backing object outside allocated RAM: '+name)
		objects.append({'name':name,'bytes':size})
		ranges.append((address,end))
	pool_bytes = sum(symbols[name][1] for name in pool_names)
	heap_bytes = symbols['ram_heap'][1] if 'ram_heap' in names else None
	total = pool_bytes+(heap_bytes or 0)
	if union_size(ranges) != total:
		raise ValueError('Overlapping lwIP backing objects')
	return {'status':'available' if names else 'not_found','static_pool_bytes':pool_bytes if pool_names else None,
		'static_heap_bytes':heap_bytes,'known_backing_bytes':total,'objects':objects,
		'note':'Recognized lwIP backing symbols only. Already included in RAM section allocation. Missing symbols do not prove absence. Sizes include backing storage overhead; not usable capacity, runtime usage or high-water.'}


def linker_ram(symbols, ram, ram_end=RAM_END):
	# .stack*_dummyはサイズ算出用であり、実スタックの開始アドレスではない。
	missing = [name for name in LINKER_SYMBOLS if name not in symbols]
	if missing:
		return {'status': 'unavailable', 'missing_symbols': missing}
	heap_start, heap_limit, bottom0, top0, bottom1, top1 = (symbols[name] for name in LINKER_SYMBOLS)
	values = {name: f'{value:#010x}' for name,value in symbols.items()}
	if not (RAM_BASE <= heap_start <= heap_limit <= ram_end-8192 and heap_limit <= bottom1 <= top1 <= bottom0 <= top0 == ram_end and heap_limit < top1 < top0):
		return {'status': 'unsupported_linker_layout', 'symbols': values}
	dummy = {'.stack_dummy': (top1, top0, bottom0), '.stack1_dummy': (heap_limit, top1, bottom1)}
	for name, (base, top, bottom) in dummy.items():
		sections = [(a,b) for a,b,e in ram if e['name'] == name]
		if len(sections)>1 or (sections and (not base <= sections[0][0] <= sections[0][1] <= top or union_size(sections)!=top-bottom)):
			return {'status': 'unsupported_linker_layout', 'symbols': values}
	other = [(a,b,e) for a,b,e in ram if e['name'] not in dummy]
	if any(a < heap_limit and b > heap_start and e['name'] != '.heap' for a,b,e in other):
		return {'status': 'overlapping_layout'}
	if any(e['name']=='.heap' and not heap_start <= a <= b <= heap_limit for a,b,e in other):
		return {'status': 'overlapping_layout'}
	stacks = []
	for core, base, bottom, top in ((0,top1,bottom0,top0),(1,heap_limit,bottom1,top1)):
		used = [(a,b) for a,b,e in other if a < top and b > base]
		floor = max([base]+[b for a,b in used])
		if floor > bottom:
			return {'status': 'overlapping_layout'}
		stacks.append({'core': core, 'linker_reserved_bytes': top-bottom, 'contiguous_bytes_below_top': top-floor,
			'bytes_below_reservation': bottom-floor})
	return {'status': 'available', 'symbols': values, 'heap_address_span_bytes': heap_limit-heap_start, 'stacks': stacks,
		'note': 'Linker bounds only. Stack symbols also describe non-ALLOC dummy reservations. Contiguous span is not a safe runtime budget.'}


def measure(data, include_lwip_pools=False, *, pico2=False):
	# メモリ容量の異なる2種のArm構成は自動判定しない。
	ram_end = PICO2_RAM_END if pico2 else RAM_END
	flash_end = PICO2_FIRMWARE_END if pico2 else FLASH_END
	if pico2 and include_lwip_pools:
		raise ValueError('Pico 2 evaluation does not support lwIP')
	if len(data) < 52:
		raise ValueError('Truncated ELF header')
	ident, kind, machine, version, _, _, shoff, _, ehsize, _, _, entsize, count, names = struct.unpack_from('<16sHHIIIIIHHHHHH', data)
	if ident[:7] != b'\x7fELF\x01\x01\x01' or (kind,machine,version,ehsize,entsize) != (2,40,1,52,40):
		raise ValueError('Unsupported ELF format')
	if not shoff or not count or not 0 < names < count or shoff < 52 or shoff+count*40 > len(data):
		raise ValueError('Invalid ELF section table')
	sections = [struct.unpack_from('<10I',data,shoff+i*40) for i in range(count)]
	_, typ, _, _, offset, size, *_ = sections[names]
	if typ != 3 or offset+size > len(data):
		raise ValueError('Invalid ELF section names')
	strings = data[offset:offset+size]
	ram, flash, other = [], [], []
	for name, typ, flags, addr, offset, size, *_ in sections:
		if not flags & 2 or not size:
			continue
		stop = addr+size
		if stop > 0x100000000 or name >= len(strings) or (typ != 8 and offset+size > len(data)):
			raise ValueError('Invalid allocated section')
		end = strings.find(b'\0',name)
		if end < 0:
			raise ValueError('Invalid section name')
		entry = {'name': strings[name:end].decode('ascii','replace'), 'address': f'{addr:#010x}', 'bytes': size, 'type': 'NOBITS' if typ == 8 else 'file-backed'}
		if RAM_BASE <= addr and stop <= ram_end:
			ram.append((addr,stop,entry))
		elif FLASH_BASE <= addr and stop <= flash_end:
			flash.append((addr,stop,entry))
		else:
			other.append(entry)
	if not flash:
		raise ValueError('No mapped Flash sections')
	used = union_size((a,b) for a,b,_ in ram)
	pools = {} if include_lwip_pools else None
	symbols = linker_symbols(data, sections, pools)
	report = {'ram_capacity_bytes': ram_end-RAM_BASE, 'ram_allocated_section_bytes': used,
		'ram_unallocated_section_bytes': ram_end-RAM_BASE-used,
		'ram_sections': [e for _,_,e in ram],
		'flash_mapped_section_bytes': union_size((a,b) for a,b,_ in flash),
		'other_allocated_sections': other,
		'linker_ram': linker_ram(symbols, ram, ram_end),
		'note': 'Section VMA only; includes represented stack/heap reservations, not runtime high-water usage. UF2 measures Flash load image.'}
	if pools is not None:
		report['lwip_pools'] = lwip_pool_report(pools, sections)
	return report


def require_runtime_stacks(report, *, pico2=False):
	# 評価構成のリンカー境界をELFから独立に照合する。実行時の安全余裕は判定しない。
	layout = report['linker_ram']
	if layout['status'] != 'available' or report['other_allocated_sections']:
		raise ValueError('Runtime stack evaluation requires a supported ELF layout')
	top = PICO2_RAM_END if pico2 else RAM_END
	core0 = 16384 if pico2 else 8192
	expected = {'__HeapLimit': hex(top-core0-16384), '__StackOneBottom': hex(top-core0-16384),
		'__StackOneTop': hex(top-core0), '__StackBottom': hex(top-core0), '__StackTop': hex(top)}
	if any(layout['symbols'].get(name) != value for name, value in expected.items()):
		raise ValueError(f'Runtime stack evaluation requires core0={core0//1024}KiB and core1=16KiB reservations')
	if layout['heap_address_span_bytes'] <= 0:
		raise ValueError('Runtime stack evaluation requires a nonempty heap address span')


def verify_history48_load_image(uf2, elf):
	"""Match RP2040 ELF physical load bytes to UF2 pages, including RAM initializers."""
	firmware_size = importlib.import_module("firmware-size")
	firmware_size.measure(uf2, "history48")
	verify_load_image(uf2, elf, firmware_size.BASE, firmware_size.BUDGETS["history48"])


def verify_load_image(uf2, elf, base, budget):
	# 呼出し側で対象ファミリー、ブロック形式、範囲と順序を検査済みの通常ページだけを受け取る。
	if not uf2 or len(uf2) % 512:
		raise ValueError('Expected complete UF2 pages')
	if len(elf) < 52 or elf[:7] != b'\x7fELF\x01\x01\x01' or struct.unpack_from('<HH', elf, 16) != (2, 40):
		raise ValueError('Expected executable little-endian ARM ELF32')
	phoff, = struct.unpack_from('<I', elf, 28)
	entry_size, count = struct.unpack_from('<HH', elf, 42)
	if entry_size != 32 or not 0 < count <= 128 or phoff < 52 or phoff + entry_size * count > len(elf):
		raise ValueError('Invalid ELF program header table')
	expected = bytearray(budget)
	ranges, pages = [], set()
	for index in range(count):
		kind, offset, _vaddr, address, size, mem_size, _flags, _align = struct.unpack_from(
			'<8I', elf, phoff + entry_size * index)
		if kind != 1 or not size:
			continue
		start = address - base
		end = start + size
		if offset + size > len(elf) or not 0 <= start < end <= budget or size > mem_size:
			raise ValueError('ELF load segment outside allowed Flash or file bounds')
		if any(start < high and low < end for low, high in ranges):
			raise ValueError('Overlapping ELF load segments')
		ranges.append((start, end))
		expected[start:end] = elf[offset:offset + size]
		pages.update(range(start // 256, (end - 1) // 256 + 1))
	if not pages:
		raise ValueError('ELF has no Flash load image')
	for offset in range(0, len(uf2), 512):
		address, = struct.unpack_from('<I', uf2, offset + 12)
		start = address - base
		if start % 256 or start // 256 not in pages:
			raise ValueError(f'UF2 page not backed by the ELF: {address:#x}')
		if uf2[offset + 32:offset + 288] != expected[start:start + 256]:
			raise ValueError(f'UF2 load bytes do not match ELF at {address:#x}')
		pages.remove(start // 256)
	if pages:
		raise ValueError('UF2 is missing ELF load pages')


def main():
	p = argparse.ArgumentParser(description='Report RP2040 ELF section allocation')
	p.add_argument('elf', type=Path)
	p.add_argument('--output', type=Path)
	p.add_argument('--require-runtime-stacks', action='store_true', help='Reject ELF layouts other than the 8/16KiB stack evaluation layout')
	p.add_argument('--lwip-pools', action='store_true', help='Report recognized static lwIP backing objects separately')
	p.add_argument('--match-history48-uf2', type=Path, help='Compare the KCH history48 UF2 payload to the ELF load image')
	a = p.parse_args()
	try:
		data = a.elf.read_bytes()
		report = measure(data, a.lwip_pools)
		if a.match_history48_uf2:
			verify_history48_load_image(a.match_history48_uf2.read_bytes(), data)
		if a.require_runtime_stacks:
			require_runtime_stacks(report)
		result = json.dumps(report, indent=2) + '\n'
		if a.output:
			a.output.write_text(result, encoding='utf-8')
		print(result,end='')
		if report['other_allocated_sections']:
			print('Inspect allocated sections outside known RP2040 memory regions',file=sys.stderr)
	except (OSError,ValueError) as e:
		print(e,file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())
