#!/usr/bin/env python3
import argparse
import json
from pathlib import Path
import struct
import sys

RAM_BASE = 0x20000000
RAM_END = 0x20042000
FLASH_BASE = 0x10000000
FLASH_END = 0x10200000


def union_size(ranges):
	# 重複したアドレス範囲を二重計上しない。
	end = total = 0
	for start, stop in sorted(ranges):
		if stop > end:
			total += stop - max(start, end)
			end = stop
	return total


def measure(data):
	# RP2040用の32bit little-endian ARM実行ファイルだけを扱う。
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
		if RAM_BASE <= addr and stop <= RAM_END:
			ram.append((addr,stop,entry))
		elif FLASH_BASE <= addr and stop <= FLASH_END:
			flash.append((addr,stop,entry))
		else:
			other.append(entry)
	if not flash:
		raise ValueError('No mapped RP2040 Flash sections')
	used = union_size((a,b) for a,b,_ in ram)
	return {'ram_capacity_bytes': RAM_END-RAM_BASE, 'ram_allocated_section_bytes': used,
		'ram_unallocated_section_bytes': RAM_END-RAM_BASE-used,
		'ram_sections': [e for _,_,e in ram],
		'flash_mapped_section_bytes': union_size((a,b) for a,b,_ in flash),
		'other_allocated_sections': other,
		'note': 'Section VMA only; includes represented stack/heap reservations, not runtime high-water usage. UF2 measures Flash load image.'}


def main():
	p = argparse.ArgumentParser(description='Report RP2040 ELF section allocation')
	p.add_argument('elf', type=Path)
	p.add_argument('--output', type=Path)
	a = p.parse_args()
	try:
		report = measure(a.elf.read_bytes())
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
