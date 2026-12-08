#!/usr/bin/env python3
import argparse
import copy
import json
from pathlib import Path
import re
import struct
import sys
import zlib

from import_vial import KEYS, MODS, action, canonical, coordinates
from import_vial_history import BOARD, convert_history

RESERVED = (1 << 18) | (1 << 20) | (1 << 21)
UNCONVERTED_SETTING_REASONS = {"1":"Grave Escape behavior is not implemented.","2":"Combo timing requires a migrated Combo.","3":"Auto Shift behavior is not implemented.","4":"Auto Shift behavior is not implemented.","5":"One Shot lock is not implemented.","6":"One Shot timeout requires a migrated One Shot trigger.","7":"Zero tapping term is not equivalent to the board default.","8":"QMK Tap/Hold policy bits are not equivalent to KeyCore interruption behavior.","9":"Mouse and scroll functions are intentionally unsupported.","10":"Mouse and scroll functions are intentionally unsupported.","11":"Mouse and scroll functions are intentionally unsupported.","12":"Mouse and scroll functions are intentionally unsupported.","13":"Mouse and scroll functions are intentionally unsupported.","14":"Mouse and scroll functions are intentionally unsupported.","15":"Mouse and scroll functions are intentionally unsupported.","16":"Mouse and scroll functions are intentionally unsupported.","17":"Mouse and scroll functions are intentionally unsupported.","18":"Tap code delay is migrated only for Macro steps.","19":"Tap hold caps delay is not implemented.","20":"Tapping toggle is not implemented.","21":"QMK Magic flags are not mapped to persistent keyboard behavior.","22":"QMK Tap/Hold policy is not equivalent to KeyCore interruption behavior.","23":"QMK Tap/Hold policy is not equivalent to KeyCore interruption behavior.","24":"QMK Tap/Hold policy is not equivalent to KeyCore interruption behavior.","25":"QMK Tap/Hold policy is not equivalent to KeyCore interruption behavior.","26":"QMK Tap/Hold policy is not equivalent to KeyCore interruption behavior.","27":"QMK Tap/Hold policy is not equivalent to KeyCore interruption behavior."}


def integer(value, minimum, maximum, label):
	if type(value) is not int or not minimum <= value <= maximum:
		raise ValueError('invalid ' + label)
	return value


def table(data, name):
	value = data.get(name, [])
	if not isinstance(value, list):
		raise ValueError('invalid ' + name + ' table')
	return value


def logical(value, plain=False):
	# マクロの文字列や未知のキーを診断へ出さない。
	if not isinstance(value, str):
		raise ValueError('unsupported logical action')
	aliases = {'KC_LCTRL':'KC_LCTL', 'KC_RCTRL':'KC_RCTL', 'KC_LSHIFT':'KC_LSFT', 'KC_RSHIFT':'KC_RSFT'}
	try:
		u, m, layer, flags = action(aliases.get(value, value), 5)
	except ValueError:
		raise ValueError('unsupported logical action') from None
	if layer or flags or (u and not 4 <= u <= 223) or (not u and not m) or (plain and (not u or m)):
		raise ValueError('unsupported logical action')
	return u, m


def macro_steps(rows, tap_delay):
	steps, held, total = [], set(), 0
	def append(step):
		if len(steps) == 64:
			raise ValueError('macro must balance press/release and fit 64 steps')
		steps.append(step)
	def wait(ms):
		nonlocal total
		integer(ms, 1, 5000, 'macro delay')
		total += ms
		if total > 20000:
			raise ValueError('macro delay budget exceeded')
		append((2, 0, 0, ms))
	def event(op, key):
		if op == 0:
			if key in held or len(held) == 8:
				raise ValueError('macro press conflict')
			held.add(key)
		else:
			if key not in held:
				raise ValueError('unbalanced macro release')
			held.remove(key)
		append((op, *key, 0))
	def tap(key):
		event(0, key)
		if tap_delay:
			wait(tap_delay)
		event(1, key)
	def text_keys(value):
		# US配列の印字可能ASCIIのみを変換し、文字列そのものは診断に出さない。
		if held or not isinstance(value, str):
			raise ValueError('unsupported macro action (text requires released keys)')
		for ch in value:
			if 'a' <= ch <= 'z':
				key = (4 + ord(ch) - ord('a'), 0)
			elif 'A' <= ch <= 'Z':
				key = (4 + ord(ch) - ord('A'), 2)
			elif ch in '1234567890':
				key = (30 + '1234567890'.index(ch), 0)
			elif ch in '!@#$%^&*()':
				key = (30 + '!@#$%^&*()'.index(ch), 2)
			elif ch in " -=[]\\;'`,./":
				key = ((44,45,46,47,48,49,51,52,53,54,55,56)[" -=[]\\;'`,./".index(ch)], 0)
			elif ch in '_+{}|:"~<>?':
				key = ((45,46,47,48,49,51,52,53,54,55,56)['_+{}|:"~<>?'.index(ch)], 2)
			else:
				raise ValueError('unsupported macro action (non-ASCII text)')
			tap(key)
	for row in rows:
		if not isinstance(row, list) or len(row) < 2:
			raise ValueError('invalid macro action')
		if row[0] == 'delay' and len(row) == 2:
			wait(row[1])
		elif row[0] == 'text' and len(row) == 2:
			text_keys(row[1])
		elif row[0] in ('tap', 'down', 'up'):
			for value in row[1:]:
				key = logical(value)
				if key[0] and key[1]:
					raise ValueError('modified macro key unsupported; use explicit modifiers')
				if row[0] == 'tap':
					tap(key)
				else:
					event(0 if row[0] == 'down' else 1, key)
		else:
			raise ValueError('unsupported macro action')
	if held or not 1 <= len(steps) <= 64:
		raise ValueError('macro must balance press/release and fit 64 steps')
	return steps


def convert_complete(data, order=None, drop_mouse=False, drop_boot=False, debounce_ms=0):
	# 旧変換器を変更せず、表現できる拡張だけを取り除いたコピーをKCHI v1へ変換する。
	if not isinstance(data, dict):
		raise ValueError('invalid Vial document')
	work = copy.deepcopy(data)
	layout = work['layout']
	cells = coordinates(layout)
	if order is not None:
		if any(not isinstance(p, (list, tuple)) or len(p) != 2 or any(type(v) is not int for v in p) for p in order) or sorted(map(tuple, order)) != sorted(cells):
			raise ValueError('invalid matrix order')
		cells = list(map(tuple, order))
	if len(cells) != 44 or len(layout) != 5:
		raise ValueError('SS44 requires 44 keys and 5 layers')
	settings = work.get('settings', {})
	if not isinstance(settings, dict):
		raise ValueError('invalid settings')
	# 標準Vialの設定IDにはデバウンスを推定で割り当てない。
	debounce_ms = integer(debounce_ms, 0, 100, 'explicit debounce ms')
	tapping_term = integer(settings['7'], 0, 10000, 'tapping term (settings 7)') if '7' in settings else 0
	macros, combos, overrides = (table(work, n) for n in ('macro', 'combo', 'key_override'))
	if any(not isinstance(m, list) for m in macros):
		raise ValueError('invalid macro slot')
	used = RESERVED
	steps, triggers, rules, replacements = [], [], [], []
	macro_key, combo_term = 64, 30
	macro_slots, bindings = set(), []
	def claim(key):
		nonlocal used
		if used & (1 << key):
			raise ValueError('reserved or conflicting physical key: ' + str(key))
		used |= 1 << key
	def values(key):
		r, c = cells[key]
		return [canonical(layer[r][c]) for layer in layout]
	def invariant(key, value):
		v = values(key)
		return v[0] == value and all(x in (value, 'KC_TRNS') for x in v[1:])
	for key, (r, c) in enumerate(cells):
		for value in values(key):
			if not isinstance(value, str):
				continue
			m = re.fullmatch(r'M(\d+)', value)
			osm = re.fullmatch(r'OSM\((MOD_[A-Z]+(?:\|MOD_[A-Z]+)*)\)', value)
			osl = re.fullmatch(r'OSL\((\d+)\)', value)
			if not (m or osm or osl):
				continue
			if not invariant(key, value):
				raise ValueError('layer-dependent extension trigger at key ' + str(key))
			claim(key)
			if m:
				macro_slot = int(m[1])
				if macro_slot >= len(macros):
					raise ValueError('undefined macro slot')
				if macro_slot in macro_slots:
					raise ValueError('duplicate physical macro trigger')
				part = macro_steps(macros[macro_slot], integer(settings.get('18', 0), 0, 1000, 'tap code delay'))
				if len(bindings) == 8 or len(steps) + len(part) > 64:
					raise ValueError('macro slot or instruction capacity exceeded')
				macro_slots.add(macro_slot)
				bindings.append((key, len(part)))
				steps.extend(part)
			else:
				mods, layer = 0, 0
				if osm:
					for name in osm[1].split('|'):
						mod = MODS.get(name[4:])
						if name[4:] == 'MEH': mod = 7
						if name[4:] == 'HYPR': mod = 15
						if not mod or mods & mod:
							raise ValueError('unsupported one shot modifier')
						mods |= mod
					if mods & 15 and mods & 240:
						raise ValueError('mixed-side one shot modifiers unsupported')
				else:
					layer = integer(int(osl[1]), 1, 4, 'one shot layer')
				triggers.append((key, mods, layer, integer(settings.get('6'), 1, 60000, 'one shot timeout (settings 6)')))
			for row in layout:
				row[r][c] = 'KC_NO'
			break
	if any(m and i not in macro_slots for i, m in enumerate(macros)):
		raise ValueError('unconverted nonempty macro slot')
	for i, row in enumerate(combos):
		if not isinstance(row, list) or len(row) != 5 or any(not isinstance(x, str) for x in row):
			raise ValueError('invalid combo slot')
		if all(x == 'KC_NO' for x in row):
			continue
		combo_term = integer(settings.get('2'), 1, 100, 'combo term (settings 2)')
		normalized = [canonical(x) for x in row[:4]]
		inputs = [x for x in normalized if x != 'KC_NO']
		if not 2 <= len(inputs) <= 4 or len(set(inputs)) != len(inputs) or normalized != inputs + ['KC_NO'] * (4-len(inputs)):
			raise ValueError('invalid combo input count or padding')
		for value in inputs:
			if value not in KEYS:
				raise ValueError('unsupported combo input key')
		u, m = logical(row[4])
		if not u:
			raise ValueError('combo requires a usage')
		# 5層の全有効レイヤー集合を列挙し、最上位レイヤーだけで物理マスクが決まることを確認する。
		columns = [values(key) for key in range(44)]
		masks = {}
		for state in range(1, 32, 2):
			active = [l for l in range(4, -1, -1) if state & (1 << l)]
			resolved = [next((v[l] for l in active if v[l] != 'KC_TRNS'), 'KC_NO') for v in columns]
			matches = [[key for key, value in enumerate(resolved) if value == code] for code in inputs]
			mask = 0
			if all(matches):
				if any(len(keys) != 1 for keys in matches):
					raise ValueError('ambiguous combo slot ' + str(i))
				mask = sum(1 << keys[0] for keys in matches)
				if mask & used:
					raise ValueError('reserved or conflicting combo slot ' + str(i))
			if active[0] in masks and masks[active[0]] != mask:
				raise ValueError('ambiguous lower-layer combo slot ' + str(i))
			masks[active[0]] = mask
		by_mask = {}
		for layer, mask in masks.items():
			if mask:
				by_mask[mask] = by_mask.get(mask, 0) | (1 << layer)
		if not by_mask:
			raise ValueError('unreachable combo slot ' + str(i))
		for mask, layers in by_mask.items():
			if any(mask & old_mask and layers & old_layers for old_mask, old_layers, _, _ in rules):
				raise ValueError('conflicting combo slot ' + str(i))
			rules.append((mask, layers, u, m))
	for index, row in enumerate(overrides):
		if not isinstance(row, dict):
			raise ValueError('invalid override slot')
		if row.get('trigger') == row.get('replacement') == 'KC_NO':
			continue
		# 有効・押下時のみ・再登録なし・別キーで解除なしに限定する。
		options = integer(row.get('options'), 0, 255, 'override options')
		if options not in (0xb1, 0xb9):
			raise ValueError('unsupported override options (slot %d, requires 0xb1 or 0xb9)' % index)
		u, _ = logical(row.get('trigger'), plain=True)
		v, mods = logical(row.get('replacement'))
		req = integer(row.get('trigger_mods'), 1, 255, 'required modifiers')
		neg = integer(row.get('negative_mod_mask'), 0, 255, 'negative modifiers')
		sup = integer(row.get('suppressed_mods'), 0, 255, 'suppressed modifiers')
		layers = integer(row.get('layers'), 1, 65535, 'override layers') & 31
		if not v or not layers or req & neg or sup & ~req:
			raise ValueError('unsupported override modifier or layer mask (slot %d)' % index)
		# OR条件と左右いずれかのAND条件を、既存形式の最小AND条件へ展開する。
		if options == 0xb9:
			masks = [1 << bit for bit in range(8) if req & (1 << bit)]
		else:
			groups = (req | (req >> 4)) & 15
			masks = [m for m in range(1, 256) if not (m & ~req) and not (m & (m >> 4) & 15) and ((m | (m >> 4)) & 15) == groups]
		if any(sup & ~m for m in masks):
			raise ValueError('unsupported override modifier or layer mask (slot %d: suppression cannot be represented)' % index)
		if len(replacements) + len(masks) > 32:
			raise ValueError('input extension capacity exceeded (override slot %d)' % index)
		for mask in masks:
			replacements.append((u, mask, neg, sup, v, mods, layers))
	if len(rules) > 16 or len(triggers) > 8 or len(replacements) > 32:
		raise ValueError('input extension capacity exceeded')
	for name in ('macro', 'combo', 'key_override'):
		work.pop(name, None)
	old, report = convert_history(work, cells, drop_mouse, drop_boot)
	nk, nd = struct.unpack_from('<II', old, 8)
	ext = b''
	if rules or steps or triggers or replacements or tapping_term or debounce_ms:
		version = 4 if debounce_ms else (3 if tapping_term else (2 if len(bindings) > 1 else 1))
		if len(bindings) == 1:
			macro_key = bindings[0][0]
		ext = struct.pack('<4sBBBBI6BH', b'KCIX', version, 44, 5, debounce_ms, BOARD, len(rules), len(steps), len(triggers), len(replacements), combo_term, macro_key, tapping_term)
		ext += b''.join(struct.pack('<QIBB2x', *r) for r in rules)
		markers = {}
		if len(bindings) > 1:
			offset = 0
			for key, count in bindings:
				markers[offset] = key + 1
				offset += count
		ext += b''.join(struct.pack('<BBBBH', s[0], s[1], s[2], markers.get(i, 0), s[3]) for i, s in enumerate(steps))
		ext += b''.join(struct.pack('<BBBxI', *t) for t in triggers)
		ext += b''.join(struct.pack('<6B2xI', *r) for r in replacements)
		ext += struct.pack('<I', zlib.crc32(ext))
	image = struct.pack('<4sB3xIII4x', b'KCHI', 2, nk, nd, len(ext)) + old[16:16+nk+nd] + ext
	image += bytes(3072-len(image))
	report['converted_extensions'] = {'combos': len(rules), 'macro_steps': len(steps), 'one_shot': len(triggers), 'overrides': len(replacements)}
	converted_timing = {}
	for name, active in (('2', rules), ('6', triggers), ('18', steps), ('7', tapping_term)):
		if active and name in settings:
			converted_timing[name] = settings[name]
			report['unconverted_settings'].pop(name, None)
	report['converted_timing_settings'] = converted_timing
	report['unconverted_setting_reasons'] = {name: UNCONVERTED_SETTING_REASONS.get(name, 'Unknown setting; no mapping inferred.') for name in report['unconverted_settings']}
	report['extension_behavior_differences'] = bool(ext)
	if debounce_ms:
		report['configured_debounce_ms'] = debounce_ms
	if tapping_term:
		report['tap_hold_behavior_differences'] = ['Only the general timing is migrated; KeyCore commits Hold on another physical key press. Tap Dance uses its own term.']
	report['one_shot_behavior_differences'] = [
		'KeyCore does not support One Shot locks; repeated presses refresh the timeout.',
		'Only a resolved ordinary non-dual key consumes the reservation; Tap/Hold, Tap Dance, Combo and Macro outputs do not.',
		'Modifiers accumulate, the last nonzero layer wins, and the latest trigger sets the shared timeout.'
	] if triggers else []
	return image, report


def main():
	p = argparse.ArgumentParser(description='Offline SS44 Vial to KCHI v2 (limited extensions)')
	p.add_argument('input', type=Path)
	p.add_argument('--matrix-order', type=Path)
	mode = p.add_mutually_exclusive_group(required=True)
	mode.add_argument('--inspect', action='store_true')
	mode.add_argument('--output', type=Path)
	p.add_argument('--accept-behavior-differences', action='store_true')
	p.add_argument('--drop-mouse', action='store_true')
	p.add_argument('--drop-boot', action='store_true')
	p.add_argument('--debounce-ms', type=int, default=0, help='explicit KeyCore input debounce 1..100 ms (0: board default, not read from Vial)')
	a = p.parse_args()
	try:
		order = json.loads(a.matrix_order.read_text()) if a.matrix_order else None
		image, report = convert_complete(json.loads(a.input.read_text()), order, a.drop_mouse, a.drop_boot, a.debounce_ms)
		if not a.inspect:
			if (report['extension_behavior_differences'] or report['tap_dance_behavior_differences'] or report['unconverted_tap_dance'] or report['unconverted_settings'] or report['unconverted_layout_options'] is not None or report['dropped']) and not a.accept_behavior_differences:
				raise ValueError('review behavior differences; --accept-behavior-differences required')
			# 既存ファイルは上書きしない。原本と順序表も保護される。
			with a.output.open('xb') as f:
				f.write(image)
		print(json.dumps(report, ensure_ascii=False, indent=2))
	except (ValueError, TypeError, KeyError, OSError) as e:
		print(str(e), file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())
