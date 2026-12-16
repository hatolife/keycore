"""認証情報台帳の内部形式。秘密値と実機操作は扱わない。"""
from datetime import date, datetime
import json
import re

PASSKEY_KINDS = ('fido2-discoverable', 'fido2-nondiscoverable', 'u2f')
KINDS = PASSKEY_KINDS + ('fido-pin', 'manager-pin', 'totp', 'hotp')
TIMES = ('created_at', 'registered_at', 'first_seen_at', 'last_verified_at', 'replaced_at', 'deleted_at', 'last_used_at')
STATES = ('pending', 'registered', 'old-registration-removed', 'deferred', 'not-required')
SOURCES = ('device', 'user', 'backup', 'host')
MAX_BYTES = 1024 * 1024
MAX_ITEMS = 1024


def fields(value, expected):
	if not isinstance(value, dict) or set(value) != set(expected):
		raise ValueError('invalid inventory fields')


def label(value, limit, required=False):
	if not isinstance(value, str) or len(value) > limit or (required and not value.strip()) or any(ord(c) < 32 or 0xd800 <= ord(c) <= 0xdfff for c in value):
		raise ValueError('invalid inventory text')


def validate_time(value):
	# 不明な日時はnullとし、日付だけの情報を時刻へ変換しない。
	if value is None:
		return
	fields(value, ('value', 'precision', 'source', 'confidence'))
	if value['source'] not in SOURCES or value['confidence'] not in ('verified', 'reported', 'estimated'):
		raise ValueError('invalid time provenance')
	v = value['value']
	if not isinstance(v, str):
		raise ValueError('invalid time value')
	if value['precision'] == 'day' and re.fullmatch(r'[0-9]{4}-[0-9]{2}-[0-9]{2}', v):
		date.fromisoformat(v)
	elif value['precision'] == 'second' and re.fullmatch(r'[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z', v):
		datetime.strptime(v, '%Y-%m-%dT%H:%M:%SZ')
	else:
		raise ValueError('invalid time precision')


def validate(doc):
	fields(doc, ('version', 'items', 'replacements') if isinstance(doc, dict) and doc.get('version') == 3 else ('version', 'items'))
	if type(doc['version']) is not int or doc['version'] not in (1, 2, 3) or not isinstance(doc['items'], list) or len(doc['items']) > MAX_ITEMS:
		raise ValueError('invalid inventory version or count')
	ids = set()
	item_fields = ('id', 'kind', 'device', 'service', 'rp_id', 'account', 'comment', 'source', 'presence', 'pin_configured', 'recovery', 'times')
	if doc['version'] >= 2:
		item_fields += ('display_label',)
	for item in doc['items']:
		fields(item, item_fields)
		ident = item['id']
		if not isinstance(ident, str) or not re.fullmatch(r'[0-9a-f]{32}', ident) or ident in ids:
			raise ValueError('invalid or duplicate inventory ID')
		ids.add(ident)
		if item['kind'] not in KINDS or item['source'] not in SOURCES or item['presence'] not in ('present', 'removed', 'unknown') or item['recovery'] not in STATES:
			raise ValueError('invalid inventory classification')
		for key, limit in (('device',128), ('service',256), ('rp_id',253), ('account',256), ('comment',512)):
			label(item[key], limit, key == 'device')
		if doc['version'] >= 2:
			label(item['display_label'], 128)
			if item['kind'] not in PASSKEY_KINDS and item['display_label']:
				raise ValueError('display label belongs to passkey record')
		if item['kind'] in ('fido-pin', 'manager-pin'):
			if item['rp_id'] or item['account'] or (item['pin_configured'] is not None and type(item['pin_configured']) is not bool):
				raise ValueError('invalid PIN metadata')
		elif item['pin_configured'] is not None:
			raise ValueError('PIN state belongs to PIN record')
		fields(item['times'], TIMES)
		for value in item['times'].values():
			validate_time(value)

	if doc['version'] == 3:
		validate_replacements(doc)


def validate_replacements(doc):
	# 新旧関係は利用者申告であり、認証器の存在確認とは独立させる。
	links = doc['replacements']
	items = {item['id']: item for item in doc['items']}
	if not isinstance(links, dict) or len(links) > len(items):
		raise ValueError('invalid replacement links')
	seen = set()
	for old, new in links.items():
		if not isinstance(new, str) or old not in items or new not in items or old == new or new in seen:
			raise ValueError('invalid replacement target')
		seen.add(new)
		a, b = items[old], items[new]
		if a['kind'] not in PASSKEY_KINDS or b['kind'] not in PASSKEY_KINDS or not a['rp_id'].strip() or not a['account'].strip() or (a['rp_id'], a['account']) != (b['rp_id'], b['account']):
			raise ValueError('replacement identity mismatch')
	for old in links:
		visited = set()
		while old in links:
			if old in visited:
				raise ValueError('cyclic replacement links')
			visited.add(old)
			old = links[old]


def plan_replacement(inventory, expected, old, new, remove=False):
	# 台帳全体の選択時点と照合し、他の編集やリンク更新を上書きしない。
	if not isinstance(expected, bytes) or inventory != expected or not isinstance(old, str) or not isinstance(new, str) or type(remove) is not bool:
		raise ValueError('invalid or stale replacement selection')
	doc = decode(inventory)
	if doc['version'] != 3:
		if remove:
			raise ValueError('replacement not found')
		if doc['version'] == 1:
			for item in doc['items']:
				item['display_label'] = ''
		doc['version'] = 3
		doc['replacements'] = {}
	links = doc['replacements']
	if remove:
		if links.get(old) != new:
			raise ValueError('replacement not found')
		del links[old]
	else:
		if old in links:
			raise ValueError('replacement already exists')
		links[old] = new
	return encode(doc)


def encode(doc):
	return _encode(doc, validate)


def _encode(doc, validator):
	validator(doc)
	data = json.dumps(doc, ensure_ascii=False, separators=(',', ':')).encode('utf-8')
	if len(data) > MAX_BYTES:
		raise ValueError('inventory too large')
	return data


def decode(data):
	return _decode(data, validate)


def _decode(data, validator):
	if not isinstance(data, bytes) or len(data) > MAX_BYTES:
		raise ValueError('invalid inventory size')
	def unique(pairs):
		result = {}
		for key, value in pairs:
			if key in result:
				raise ValueError('duplicate inventory field')
			result[key] = value
		return result
	try:
		doc = json.loads(data.decode('utf-8'), object_pairs_hook=unique)
		validator(doc)
		return doc
	except (UnicodeError, RecursionError, TypeError) as error:
		raise ValueError('invalid inventory') from error


def recovery_items(doc):
	# 台帳上の進捗だけを返し、サービス側の登録状態は変更しない。
	validate(doc)
	return [dict(id=i['id'], kind=i['kind'], service=i['service'], account=i['account'], device=i['device'], recovery=i['recovery']) for i in doc['items'] if i['presence'] != 'removed' and i['recovery'] != 'not-required']


def recovery_records(inventory, sort_by='registered_at', newest_first=True):
	# 全記録を返し、対象外に変更した記録も再選択できるようにする。
	if sort_by not in TIMES or type(newest_first) is not bool:
		raise ValueError('invalid inventory order')
	items = decode(inventory)['items']
	known = [i for i in items if i['times'][sort_by] is not None]
	unknown = [i for i in items if i['times'][sort_by] is None]
	# 日付精度の記録は同日内の末尾とし、時刻の前後関係は推定しない。
	known.sort(key=lambda i: i['times'][sort_by]['value'][11:], reverse=newest_first)
	known.sort(key=lambda i: i['times'][sort_by]['precision'] == 'day')
	known.sort(key=lambda i: i['times'][sort_by]['value'][:10], reverse=newest_first)
	return known + unknown


def plan_recovery(inventory, expected, recovery):
	# 利用者申告の進捗だけを変更し、認証器・サービスの存在状態や日時は変更しない。
	if not isinstance(recovery, str) or recovery not in STATES:
		raise ValueError('invalid recovery state')
	doc = decode(inventory)
	validate(dict(version=min(doc['version'], 2), items=[expected]))
	for item in doc['items']:
		if item['id'] != expected['id']:
			continue
		if item != expected:
			raise ValueError('selected record changed')
		item['recovery'] = recovery
		return encode(doc)
	raise ValueError('selected record not found')
