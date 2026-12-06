"""部分バックアップの内部形式と上書き計画。ファイル/デバイスには書き込まない。"""
import json
from credential_inventory import encode as encode_inventory, decode as decode_inventory
from keymap_history import History
from history_backup_image import extract_entry, inspect_section, make_section

MAX_BYTES = 2 * 1024 * 1024
KINDS = ('keyboard', 'revision', 'inventory')


def packed(value):
	return json.dumps(value, ensure_ascii=False, separators=(',', ':')).encode('utf-8')


def unique(pairs):
	result = {}
	for key, value in pairs:
		if key in result:
			raise ValueError('duplicate backup field')
		result[key] = value
	return result


def decode(data):
	# 未選択項目も含めて文書全体を検証する。
	if not isinstance(data, bytes) or len(data) > MAX_BYTES:
		raise ValueError('invalid backup size')
	try:
		doc = json.loads(data.decode('utf-8'), object_pairs_hook=unique)
		if not isinstance(doc, dict) or set(doc) != {'version', 'sections'} or type(doc['version']) is not int or doc['version'] != 1:
			raise ValueError('invalid backup version')
		sections = doc['sections']
		if not isinstance(sections, dict) or not sections or set(sections) - set(KINDS) or ('keyboard' in sections and 'revision' in sections):
			raise ValueError('invalid backup sections')
		for kind, value in sections.items():
			if kind == 'inventory':
				decode_inventory(packed(value))
			elif isinstance(value, dict) and value.get('version') == 2:
				inspect_section(value, kind == 'revision')
			else:
				h = History.decode(packed(value))
				if kind == 'revision' and len(h.items) != 1:
					raise ValueError('expected one revision')
		return sections
	except (UnicodeError, RecursionError, TypeError) as error:
		raise ValueError('invalid backup') from error


def selection(kinds):
	if not isinstance(kinds, (tuple, list)) or not kinds or any(k not in KINDS for k in kinds) or len(set(kinds)) != len(kinds):
		raise ValueError('invalid selection')
	return tuple(kinds)


def export(kinds, history=None, inventory=None, revision=None):
	# 指定された分類だけを取り出す。暗号化は外側で行う。
	kinds = selection(kinds)
	if (revision is not None) != ('revision' in kinds):
		raise ValueError('revision selection mismatch')
	sections = {}
	for kind in kinds:
		if kind == 'inventory':
			sections[kind] = json.loads(encode_inventory(inventory))
		elif kind == 'keyboard':
			sections[kind] = json.loads(history.encode())
		else:
			r = history.get(revision)
			h = History(r.image, r.name, r.comment, r.saved_at)
			h.protect(1, r.protected)
			sections[kind] = json.loads(h.encode())
	data = packed(dict(version=1, sections=sections))
	decode(data)
	return data


def export_device_history(kind, image, inventory=None):
	# 本体から取得・検証済みのKCH/KCEだけを収録する。台帳は明示指定時のみ追加する。
	if kind not in ('keyboard', 'revision'):
		raise ValueError('invalid device history selection')
	sections = {kind: make_section(image, kind == 'revision')}
	if inventory is not None:
		sections['inventory'] = json.loads(encode_inventory(inventory))
	data = packed(dict(version=1, sections=sections))
	decode(data)
	return data


def export_device_entry(history_image, ident, inventory=None):
	# 全履歴から個別世代を取り出し、選択外の履歴を含めない。
	return export_device_history('revision', extract_entry(history_image, ident), inventory)


def plan_import(data, kinds, history, inventory, target=None):
	# 現在の状態を変更せず、検証済みの置換候補と復帰用の元状態を返す。
	sections = decode(data)
	kinds = selection(kinds)
	if any(k not in sections for k in kinds) or (target is not None and 'revision' not in kinds):
		raise ValueError('selection not in backup')
	# 旧PC履歴の置換処理を本体履歴へ流用しない。実機側の承認付き取込を要求する。
	if any(k in ('keyboard', 'revision') and sections[k].get('version') == 2 for k in kinds):
		raise ValueError('device history requires authorized device import')
	old_history, old_inventory = history.encode(), encode_inventory(inventory)
	new_history, new_inventory = old_history, old_inventory
	if 'keyboard' in kinds:
		incoming = History.decode(packed(sections['keyboard']))
		for r in incoming.items:
			history.check_image(r.image)
		# 既存の保護設定を暗黙に削除/変更しない。
		for r in history.items:
			if r.protected and not any((r.image, r.name, r.comment, r.saved_at, r.protected) == (i.image, i.name, i.comment, i.saved_at, i.protected) for i in incoming.items):
				raise ValueError('protected revision would be lost')
		active = history.get(history.active).image
		match = next((r for r in incoming.items if r.image == active), None)
		if match is None:
			raise ValueError('active revision would be lost')
		# インポートだけでは実機の使用中設定を変更しない。
		incoming.activate(match.id, active)
		new_history = incoming.encode()
	if 'revision' in kinds:
		r = History.decode(packed(sections['revision'])).items[0]
		history.check_image(r.image)
		candidate = History.decode(old_history)
		if target is not None:
			old = candidate.get(target)
			if old.protected or old.id == candidate.active:
				raise ValueError('cannot overwrite protected or active revision')
			# 他の世代を削除せず、対象のローカルIDを維持して上書きする。
			doc = json.loads(old_history)
			source = sections['revision']['items'][0].copy()
			source['id'] = target
			doc['items'] = [source if i['id'] == target else i for i in doc['items']]
			candidate = History.decode(packed(doc))
		else:
			if any(i.image == r.image for i in candidate.items):
				raise ValueError('revision already exists; select explicit target')
			ident = candidate.save(r.image, r.name, r.comment, r.saved_at)
			candidate.protect(ident, r.protected)
		new_history = candidate.encode()
	if 'inventory' in kinds:
		new_inventory = encode_inventory(sections['inventory'])
	return dict(before=(old_history, old_inventory), after=(new_history, new_inventory), selected=kinds)
