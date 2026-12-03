#!/usr/bin/env python3
import argparse
import json
from pathlib import Path
import struct
import sys

BASE = 0x10000000
BUDGETS = {'auth': 0x100000, 'reserved': 0xfe000, 'history48': 0xf4000, 'split': 0x200000}


def measure(data, profile):
	# ファイルサイズとFlash占有範囲を区別し、許可領域を検査する。
	budget = BUDGETS[profile]
	if not data or len(data) % 512:
		raise ValueError('Invalid UF2 length')
	count = len(data) // 512
	indices, pages = set(), set()
	for off in range(0, len(data), 512):
		m1, m2, flags, address, size, index, total, family = struct.unpack_from('<8I', data, off)
		end, = struct.unpack_from('<I', data, off + 508)
		if (m1, m2, end) != (0x0a324655, 0x9e5d5157, 0x0ab16f30):
			raise ValueError('Invalid UF2 magic')
		if flags != 0x2000 or family != 0xe48bff56 or size != 256 or address % 256:
			raise ValueError('Unsupported RP2040 UF2 block')
		if not BASE <= address <= BASE + budget - size:
			raise ValueError(f'UF2 outside {profile} budget: {address:#x}')
		if total != count or index >= count or index in indices or address in pages:
			raise ValueError('Duplicate or inconsistent UF2 block')
		indices.add(index)
		pages.add(address)
	if BASE not in pages:
		raise ValueError('UF2 has no boot block')
	payload = count * 256
	span = max(pages) + 256 - BASE
	warning = 'none'
	if span * 100 >= budget * 90:
		warning = 'critical'
	elif span * 100 >= budget * 80:
		warning = 'attention'
	return {'profile': profile, 'uf2_bytes': len(data), 'payload_bytes': payload,
		'flash_span_bytes': span, 'highest_address': f'{BASE + span - 1:#010x}',
		'gap_bytes': span - payload, 'budget_bytes': budget, 'headroom_bytes': budget - span,
		'usage_percent': round(100 * span / budget, 3), 'warning': warning}


def main():
	p = argparse.ArgumentParser(description='Measure and validate RP2040 UF2 size')
	p.add_argument('uf2', type=Path)
	p.add_argument('--profile', choices=BUDGETS, required=True)
	p.add_argument('--output', type=Path)
	a = p.parse_args()
	try:
		report = measure(a.uf2.read_bytes(), a.profile)
		result = json.dumps(report, indent=2) + '\n'
		if a.output:
			a.output.write_text(result, encoding='utf-8')
		print(result, end='')
		if report['warning'] != 'none':
			print('Flash size warning: ' + report['warning'], file=sys.stderr)
	except (OSError, ValueError) as e:
		print(e, file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())
