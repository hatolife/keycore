#!/usr/bin/env python3
import argparse
import copy
import json
from pathlib import Path
import re
import struct
import sys
import zlib

from import_vial import action, convert, inspect

BOARD = 0x53533434
CAPACITY = 32


def dance_record(row, layer, key, layers):
	# Vialの4動作を既存のKCTDレコードへ変換する。
	if not isinstance(row, list) or len(row) != 5 or any(not isinstance(v, str) for v in row[:4]):
		raise ValueError('invalid Tap Dance definition')
	term = row[4]
	if type(term) is not int or not 1 <= term <= 65535:
		raise ValueError('invalid Tap Dance term')
	tap, hold, double, tap_hold = (action(v, layers) for v in row[:4])
	if any(a[3] for a in (tap, hold, double, tap_hold)):
		raise ValueError('dual or transparent Tap Dance action is unsupported')
	empty = (0, 0, 0, 0)
	if double == empty and tap != empty:
		raise ValueError('implicit repeated single-tap fallback cannot be represented')
	if hold == empty:
		hold = tap
	mask = int(tap_hold != empty)
	return struct.pack('<HBBBBH', key, layer, 0, 2, mask, term) + bytes(tap + double + empty + hold + tap_hold + empty)


def _prepare_history(data, order=None, drop_mouse=False, drop_boot=False, allow_advanced=False):
	# 変換不可の割当も位置付きで収集し、検査中は原本を変更しない。
	if not isinstance(data, dict):
		raise ValueError('invalid Vial document')
	work = copy.deepcopy(data)
	layout = work['layout']
	slots = work.pop('tap_dance', [])
	if not isinstance(slots, list):
		raise ValueError('invalid Tap Dance table')
	cells = inspect(work, BOARD, order, drop_mouse, drop_boot, allow_advanced)['matrix_order']
	records, references, errors = [], [], []
	for layer, rows in enumerate(layout):
		for key, (r, c) in enumerate(cells):
			value = rows[r][c]
			match = re.fullmatch(r'TD\((\d+)\)', value) if isinstance(value, str) else None
			if not match:
				continue
			slot = int(match[1])
			try:
				if slot >= len(slots):
					raise ValueError('undefined Tap Dance slot')
				if len(records) >= CAPACITY:
					raise ValueError('SS44 Tap Dance capacity exceeded')
				records.append(dance_record(slots[slot], layer, key, len(layout)))
			except ValueError as e:
				errors.append({'layer': layer, 'row': r, 'col': c, 'key': value, 'reason': f'TD({match[1]}): {e}'})
			else:
				references.append({'layer': layer, 'row': r, 'col': c, 'key_id': key, 'slot': slot})
			rows[r][c] = 'KC_NO'
	report = inspect(work, BOARD, order, drop_mouse, drop_boot, allow_advanced)
	positions = {tuple(cell): i for i, cell in enumerate(cells)}
	report['unsupported_keys'].extend(errors)
	report['unsupported_keys'].sort(key=lambda e: (e['layer'], positions[(e['row'], e['col'])]))
	report['convertible'] = not (report['unsupported_keys'] or report['blocked_advanced'])
	used = {r['slot'] for r in references}
	report['tap_dance_references'] = references
	report['unconverted_tap_dance'] = [{'slot': i, 'definition': row} for i, row in enumerate(slots) if i not in used]
	report['tap_dance_behavior_differences'] = ['KeyCore commits at two taps; Vial supports repeated taps and has different interruption timing.'] if references else []
	return work, records, report


def inspect_history(data, order=None, drop_mouse=False, drop_boot=False, allow_advanced=False):
	return _prepare_history(data, order, drop_mouse, drop_boot, allow_advanced)[2]


def convert_history(data, order=None, drop_mouse=False, drop_boot=False, allow_advanced=False):
	# 検査に成功した場合だけKCKMとKCTDを一体のSS44用KCHIとして生成する。
	work, records, report = _prepare_history(data, order, drop_mouse, drop_boot, allow_advanced)
	if report['blocked_advanced']:
		raise ValueError('unsupported active features: '+', '.join(report['blocked_advanced']))
	if report['unsupported_keys']:
		raise ValueError('\n'.join(f"{e['layer']}:{e['row']}:{e['col']}: {e['reason']}" for e in report['unsupported_keys']))
	keymap, _ = convert(work, BOARD, order, drop_mouse, drop_boot, allow_advanced)
	dance = struct.pack('<4sBBHI', b'KCTD', 1, 5, 44, BOARD) + b''.join(records)
	dance += struct.pack('<I', zlib.crc32(dance))
	image = struct.pack('<4sB3xII', b'KCHI', 1, len(keymap), len(dance)) + keymap + dance
	image += bytes(16 + CAPACITY * 32 - len(dance))
	return image, report


def main():
	p = argparse.ArgumentParser(description='Offline Vial to SS44 KCHI migration')
	p.add_argument('input', type=Path)
	p.add_argument('--matrix-order', type=Path)
	mode = p.add_mutually_exclusive_group(required=True)
	mode.add_argument('--output', type=Path)
	mode.add_argument('--inspect', action='store_true')
	p.add_argument('--accept-dance-differences', action='store_true')
	p.add_argument('--drop-mouse', action='store_true')
	p.add_argument('--drop-boot', action='store_true')
	p.add_argument('--allow-advanced', action='store_true')
	args = p.parse_args()
	try:
		order = json.loads(args.matrix_order.read_text()) if args.matrix_order else None
		data = json.loads(args.input.read_text())
		if args.inspect:
			report = inspect_history(data, order, args.drop_mouse, args.drop_boot, args.allow_advanced)
			print(json.dumps(report, ensure_ascii=False, indent=2))
			return 0 if report['convertible'] else 1
		image, report = convert_history(data, order, args.drop_mouse, args.drop_boot, args.allow_advanced)
		if (report['tap_dance_behavior_differences'] or report['unconverted_tap_dance']) and not args.accept_dance_differences:
			raise ValueError('review Tap Dance behavior and unused slots; --accept-dance-differences required')
		for source in (args.input, args.matrix_order):
			if source is not None and (args.output.resolve() == source.resolve() or (args.output.exists() and args.output.samefile(source))):
				raise ValueError('output must not overwrite an input file')
		with args.output.open('xb') as out:
			out.write(image)
		print(json.dumps(report, ensure_ascii=False, indent=2))
	except (ValueError, KeyError, TypeError, OSError) as e:
		print(str(e), file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())
