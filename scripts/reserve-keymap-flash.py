#!/usr/bin/env python3
import argparse
import hashlib
import json
from pathlib import Path
import struct
import sys

BASE = 0x10000000
LIMIT = 0x100fe000
HISTORY_LIMIT = 0x100fa000
HISTORY_48_LIMIT = 0x100f4000
FAMILY = 0xe48bff56


def reservation_limit(history=False, history48=False):
	if history and history48:
		raise ValueError('Conflicting history reservation modes')
	if history48:
		return HISTORY_48_LIMIT
	return HISTORY_LIMIT if history else LIMIT


def reserve(source, history=False, history48=False):
	# SDKの既定リンカー定義を利用し、Flashのリンク可能範囲だけを狭める。
	anchor = 'INCLUDE "pico_flash_region.ld"'
	if source.count(anchor) != 1:
		raise ValueError('Unexpected Pico SDK linker script')
	if '__flash_binary_start' not in source or '__flash_binary_end' not in source:
		raise ValueError('Missing Pico SDK binary boundary symbols')
	# 履歴候補は明示指定時のみ生成し、既定の予約領域は維持する。
	limit = reservation_limit(history, history48)
	return source.replace(anchor, f'FLASH(rx) : ORIGIN = 0x10000000, LENGTH = {limit-BASE:#x}', 1) + f'\n/* KeyCore reserved layout: absolute XIP addresses, not stored values. */\n__keycore_reserved_start = ORIGIN(FLASH) + LENGTH(FLASH);\n__keycore_reserved_end = __keycore_reserved_start + {0x10100000-limit:#x};\nASSERT(__flash_binary_start == ORIGIN(FLASH), "KeyCore invalid firmware start")\nASSERT(__flash_binary_end > __flash_binary_start && __flash_binary_end <= __keycore_reserved_start, "KeyCore firmware overlaps reserved Flash")\nASSERT(__keycore_reserved_start == {limit:#x} && __keycore_reserved_end == 0x10100000, "KeyCore invalid reserved layout")\n'


def verify_uf2(data, history=False, history48=False):
	# RP2040の通常UF2のみを許可し、予約領域・認証領域・RAMへの書き込みを拒否する。
	if not data or len(data) % 512:
		raise ValueError('Invalid UF2 length')
	limit = reservation_limit(history, history48)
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
		if not BASE <= address < limit or size > limit - address:
			raise ValueError(f'UF2 writes outside firmware region: {address:#x}')
		if total != count or index >= count or index in blocks or address in pages:
			raise ValueError('Duplicate or inconsistent UF2 block')
		blocks.add(index)
		pages.add(address)
	if BASE not in pages:
		raise ValueError('UF2 has no boot block')
	return count


# 信頼済みの48KiBビルド出力をファイル内容と対応付ける。署名・実機の更新許可ではない。
def history48_manifest(data, compact=False):
	verify_uf2(data, history48=True)
	return {'version': 1, 'board': 'ss44-rp2040-zero', 'layout': 'history48',
		'format': 'KCH2/KCHI2' if compact else 'KCH1/KCHI1', 'reserved_start': HISTORY_48_LIMIT,
		'sha256': hashlib.sha256(data).hexdigest()}


def verify_history48_update(data, manifest, compact=False):
	# 旧版は実サイズが収まっていても互換性が確認できないため拒否する。
	expected = history48_manifest(data, compact)
	if type(manifest) is not dict or type(manifest.get('version')) is not int or type(manifest.get('reserved_start')) is not int or manifest != expected:
		raise ValueError('History48 update requires matching trusted build manifest')
	return len(data) // 512


def main():
	p = argparse.ArgumentParser(description='Reserve KeyCore RP2040 keymap Flash and validate UF2')
	sub = p.add_subparsers(dest='mode', required=True)
	r = sub.add_parser('reserve')
	r.add_argument('source', type=Path)
	r.add_argument('output', type=Path)
	r_mode = r.add_mutually_exclusive_group()
	r_mode.add_argument('--history', action='store_true', help='Experimental 24 KiB candidate; does not enable firmware writes')
	r_mode.add_argument('--history-48', action='store_true', help='48 KiB history layout; does not enable firmware writes')
	v = sub.add_parser('verify')
	v.add_argument('uf2', type=Path)
	v_mode = v.add_mutually_exclusive_group()
	v_mode.add_argument('--history', action='store_true')
	v_mode.add_argument('--history-48', action='store_true')
	m = sub.add_parser('history48-manifest', help='For trusted history48 build output only')
	m.add_argument('uf2', type=Path)
	m.add_argument('manifest', type=Path)
	m.add_argument('--compact-history', action='store_true', help='KCH v2/KCHI v2 firmware')
	u = sub.add_parser('verify-history48-update', help='Read-only preflight, not a firmware authenticity check')
	u.add_argument('uf2', type=Path)
	u.add_argument('manifest', type=Path)
	u.add_argument('--compact-history', action='store_true', help='Require KCH v2/KCHI v2 firmware')
	a = p.parse_args()
	try:
		if a.mode == 'reserve':
			a.output.write_text(reserve(a.source.read_text(), a.history, a.history_48), encoding='utf-8')
		elif a.mode == 'verify':
			print(f'UF2 firmware region verified: {verify_uf2(a.uf2.read_bytes(), a.history, a.history_48)} blocks')
		elif a.mode == 'history48-manifest':
			a.manifest.write_text(json.dumps(history48_manifest(a.uf2.read_bytes(), a.compact_history), indent=2) + '\n', encoding='utf-8')
		else:
			print(f'History48 update preflight verified: {verify_history48_update(a.uf2.read_bytes(), json.loads(a.manifest.read_text(encoding="utf-8")), a.compact_history)} blocks')
	except (OSError, ValueError) as e:
		print(e, file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())
