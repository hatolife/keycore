"""暗号化保存庫向けの照合レコード。鍵・生識別子・ファイルは保存しない。"""
from hashlib import sha256
import hmac
import json
import re
from credential_catalog import Credential
from credential_inventory import decode, fields, MAX_ITEMS

MAX_BYTES = 128 * 1024
EMPTY_BINDINGS = b'{"version":1,"key_check":null,"bindings":{}}'


def _unique(pairs):
	result = {}
	for key, value in pairs:
		if key in result:
			raise ValueError('duplicate binding field')
		result[key] = value
	return result


def _load(inventory, bindings):
	# 旧台帳に照合情報を推測して付与せず、保存庫から取得した組だけを検証する。
	items = {item['id']: item for item in decode(inventory)['items']}
	if not isinstance(bindings, bytes) or len(bindings) > MAX_BYTES:
		raise ValueError('invalid binding size')
	try:
		doc = json.loads(bindings.decode('utf-8'), object_pairs_hook=_unique)
		fields(doc, ('version', 'key_check', 'bindings'))
		links = doc['bindings']
		if type(doc['version']) is not int or doc['version'] != 1 or not isinstance(links, dict) or len(links) > MAX_ITEMS:
			raise ValueError('invalid binding format')
		check = doc['key_check']
		if (check is None and links) or (check is not None and (not isinstance(check, str) or not re.fullmatch(r'[0-9a-f]{64}', check))):
			raise ValueError('invalid binding key check')
		seen = set()
		for ident, tag in links.items():
			item = items.get(ident)
			if item is None or item['kind'] != 'fido2-discoverable' or item['source'] != 'device' or not item['rp_id'] or not isinstance(tag, str) or not re.fullmatch(r'[0-9a-f]{64}', tag) or tag in seen:
				raise ValueError('invalid binding record')
			seen.add(tag)
		return items, links, check
	except (UnicodeError, RecursionError, TypeError) as error:
		raise ValueError('invalid binding data') from error


def validate_bindings(inventory, bindings):
	_load(inventory, bindings)


def _parts(key, device_identity, credential):
	# 本体の信頼済み内部経路から得た個体識別子と用途専用鍵のみを受け取る。
	if not isinstance(key, bytes) or len(key) != 32 or not isinstance(device_identity, bytes) or not 16 <= len(device_identity) <= 64 or not isinstance(credential, Credential):
		raise ValueError('invalid binding context')
	if not isinstance(credential.rp_id, str) or not 1 <= len(credential.rp_id) <= 253 or not credential.rp_id.strip():
		raise ValueError('invalid binding RP')
	if not isinstance(credential.credential_id, bytes) or not 1 <= len(credential.credential_id) <= 4096 or not isinstance(credential.user_id, bytes) or not 1 <= len(credential.user_id) <= 64:
		raise ValueError('invalid binding credential')
	return (device_identity, credential.rp_id.encode('utf-8'), credential.credential_id, credential.user_id)


def _key_check(key, check):
	# 異なる鍵で既存レコードを未照合扱いにして重複登録しない。
	value = hmac.new(key, b'KeyCore/passkey-binding-key/v1', sha256).hexdigest()
	if check is not None and not hmac.compare_digest(check, value):
		raise ValueError('binding key mismatch')
	return value


def _tag(key, ident, parts):
	# 台帳IDを含め、異なる記録へのタグの付け替えを検出する。
	message = b'KeyCore/passkey-binding/v1\x00'
	for part in (ident.encode('ascii'),) + parts:
		message += len(part).to_bytes(4, 'big') + part
	return hmac.new(key, message, sha256).hexdigest()


def _matches(items, links, key, credential, parts):
	return [ident for ident, tag in links.items() if items[ident]['rp_id'] == credential.rp_id and hmac.compare_digest(tag, _tag(key, ident, parts))]


def plan_binding(inventory, bindings, ident, key, device_identity, credential):
	# 台帳追加候補に対してのみ呼び出し、台帳と照合レコードを一括保存する。
	items, links, check = _load(inventory, bindings)
	parts = _parts(key, device_identity, credential)
	check = _key_check(key, check)
	item = items.get(ident) if isinstance(ident, str) else None
	if item is None or ident in links or item['kind'] != 'fido2-discoverable' or item['source'] != 'device' or item['presence'] != 'present' or item['rp_id'] != credential.rp_id or item['account'] != credential.account or item['service'] != credential.service:
		raise ValueError('invalid new binding target')
	if _matches(items, links, key, credential, parts):
		raise ValueError('credential already bound')
	links[ident] = _tag(key, ident, parts)
	candidate = json.dumps(dict(version=1, key_check=check, bindings=links), separators=(',', ':'), sort_keys=True).encode('utf-8')
	validate_bindings(inventory, candidate)
	return candidate


def resolve_binding(inventory, bindings, key, device_identity, credential):
	# 同名からの照合や消失時の削除判定は行わず、一意の現存記録のみ返す。
	items, links, check = _load(inventory, bindings)
	parts = _parts(key, device_identity, credential)
	check = _key_check(key, check)
	matches = _matches(items, links, key, credential, parts)
	if len(matches) > 1:
		raise ValueError('ambiguous binding')
	if not matches or items[matches[0]]['presence'] == 'removed':
		return None
	return items[matches[0]]
