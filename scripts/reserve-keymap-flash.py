#!/usr/bin/env python3
import argparse
from pathlib import Path
import struct
import sys

BASE = 0x10000000
LIMIT = 0x100fe000
FAMILY = 0xe48bff56


def reserve(source):
	# SDKの既定リンカー定義を利用し、Flashのリンク可能範囲だけを狭める。
	anchor = 'INCLUDE "pico_flash_region.ld"'
	if source.count(anchor) != 1:
		raise ValueError('Unexpected Pico SDK linker script')
	if '__flash_binary_start' not in source or '__flash_binary_end' not in source:
		raise ValueError('Missing Pico SDK binary boundary symbols')
	return source.replace(anchor, 'FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 0xfe000', 1) + '\n/* KeyCore reserved layout: absolute XIP addresses, not stored values. */\n__keycore_reserved_start = ORIGIN(FLASH) + LENGTH(FLASH);\n__keycore_reserved_end = __keycore_reserved_start + 0x2000;\nASSERT(__flash_binary_start == ORIGIN(FLASH), "KeyCore invalid firmware start")\nASSERT(__flash_binary_end > __flash_binary_start && __flash_binary_end <= __keycore_reserved_start, "KeyCore firmware overlaps reserved Flash")\nASSERT(__keycore_reserved_start == 0x100fe000 && __keycore_reserved_end == 0x10100000, "KeyCore invalid reserved layout")\n'


def verify_uf2(data):
	# RP2040の通常UF2のみを許可し、予約領域・認証領域・RAMへの書き込みを拒否する。
	if not data or len(data) % 512:
		raise ValueError('Invalid UF2 length')
	count = len(data) // 512
	blocks = set()
	pages = set()
	for offset in range(0, len(data), 512):
		magic1, magic2, flags, address, size, index, total, family = struct.unpack_from('<8I', data, offset)
		end, = struct.unpack_from('<I', data, offset + 508)
		if (magic1, magic2, end) != (0x0a324655, 0x9e5d5157, 0x0ab16f30):
			raise ValueError('Invalid UF2 magic')
		if flags != 0x2000 or family != FAMILY or size != 256 or address % 256:
			raise ValueError('Unsupported RP2040 UF2 block')
		if not BASE <= address < LIMIT or size > LIMIT - address:
			raise ValueError(f'UF2 writes outside firmware region: {address:#x}')
		if total != count or index >= count or index in blocks or address in pages:
			raise ValueError('Duplicate or inconsistent UF2 block')
		blocks.add(index)
		pages.add(address)
	if BASE not in pages:
		raise ValueError('UF2 has no boot block')
	return count


def main():
	p = argparse.ArgumentParser(description='Reserve KeyCore RP2040 keymap Flash and validate UF2')
	sub = p.add_subparsers(dest='mode', required=True)
	r = sub.add_parser('reserve')
	r.add_argument('source', type=Path)
	r.add_argument('output', type=Path)
	v = sub.add_parser('verify')
	v.add_argument('uf2', type=Path)
	a = p.parse_args()
	try:
		if a.mode == 'reserve':
			a.output.write_text(reserve(a.source.read_text()), encoding='utf-8')
		else:
			print(f'UF2 firmware region verified: {verify_uf2(a.uf2.read_bytes())} blocks')
	except (OSError, ValueError) as e:
		print(e, file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())
