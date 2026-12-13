"""暗号化本体保存専用の台帳と個体照合情報の組。バックアップ形式とは分離する。"""
from hashlib import sha256
from hmac import compare_digest, new as hmac_new
import json
import re
from credential_catalog import Catalog, Credential
from credential_inventory import MAX_BYTES, decode, encode, fields, label, validate_time
from inventory_capture import plan_capture

MAX_LOCAL_BYTES = MAX_BYTES + 128 * 1024


def binding_tag(key, device_identity, credential):
	# 個体認証済みの安定IDと専用鍵を信頼済み上位層から受け取る。
	if not isinstance(key, bytes) or len(key) != 32 or not any(key) or not isinstance(device_identity, bytes) or len(device_identity) != 32 or not any(device_identity) or not isinstance(credential, Credential):
		raise ValueError('invalid binding inputs')
	label(credential.rp_id, 253, True)
	if not isinstance(credential.credential_id, bytes) or not 1 <= len(credential.credential_id) <= 4096 or not isinstance(credential.user_id, bytes) or not 1 <= len(credential.user_id) <= 64:
		raise ValueError('invalid credential identifier')
	parts = (device_identity, credential.rp_id.encode('utf-8'), credential.credential_id, credential.user_id)
	mac = hmac_new(key, b'KeyCore/Inventory/v1/binding\0', sha256)
	for part in parts:
		mac.update(len(part).to_bytes(2, 'big'))
		mac.update(part)
	return mac.hexdigest()


def pack(inventory, bindings, key_check=None):
	return _pack(inventory, bindings, key_check, decode)


def _pack(inventory, bindings, key_check, decode_inventory):
	# 台帳と照合表は同じ暗号化コミットで保存する。単独の照合表は受理しない。
	doc = decode_inventory(inventory)
	items = {i['id']: i for i in doc['items']}
	if not isinstance(bindings, dict) or len(bindings) > len(items):
		raise ValueError('invalid bindings')
	if bindings:
		if not isinstance(key_check, str) or not re.fullmatch(r'[0-9a-f]{64}', key_check):
			raise ValueError('invalid binding key check')
	elif key_check is not None:
		raise ValueError('unexpected binding key check')
	seen = set()
	for tag, ident in bindings.items():
		if not isinstance(tag, str) or not re.fullmatch(r'[0-9a-f]{64}', tag) or not isinstance(ident, str) or ident not in items or ident in seen:
			raise ValueError('invalid binding reference')
		item = items[ident]
		if item['kind'] != 'fido2-discoverable' or item['source'] != 'device':
			raise ValueError('invalid bound record')
		seen.add(ident)
	data = json.dumps(dict(version=1, inventory=doc, bindings=bindings, key_check=key_check), ensure_ascii=False, separators=(',', ':')).encode('utf-8')
	if len(data) > MAX_LOCAL_BYTES:
		raise ValueError('local inventory too large')
	return data


def unpack(data):
	return _unpack(data, encode, decode)


def _unpack(data, encode_inventory, decode_inventory):
	if not isinstance(data, bytes) or len(data) > MAX_LOCAL_BYTES:
		raise ValueError('invalid local inventory size')
	def unique(pairs):
		result = {}
		for k, v in pairs:
			if k in result:
				raise ValueError('duplicate local inventory field')
			result[k] = v
		return result
	try:
		doc = json.loads(data.decode('utf-8'), object_pairs_hook=unique)
		fields(doc, ('version', 'inventory', 'bindings', 'key_check'))
		if type(doc['version']) is not int or doc['version'] != 1:
			raise ValueError('invalid local inventory version')
		inventory = encode_inventory(doc['inventory'])
		_pack(inventory, doc['bindings'], doc['key_check'], decode_inventory)
		return inventory, doc['bindings'], doc['key_check']
	except (TypeError, UnicodeError, RecursionError) as error:
		raise ValueError('invalid local inventory') from error


def plan_bound_capture(local, expected, key, device_identity, selected, fresh_catalog, device, observed_at, confirmed):
	# 接続・再認証世代の検証後、排他的な上位サービスから呼び出す。
	if not isinstance(expected, bytes) or local != expected or confirmed is not True or not isinstance(fresh_catalog, Catalog):
		raise ValueError('stale or unconfirmed binding')
	tag = binding_tag(key, device_identity, selected)
	matches = [c for c in fresh_catalog.credentials if c.credential_id == selected.credential_id]
	if len(matches) != 1 or matches[0] != selected:
		raise ValueError('selected credential changed')
	inventory, bindings, key_check = unpack(local)
	check = hmac_new(key, b'KeyCore/Inventory/v1/key-check', sha256).hexdigest()
	if key_check is not None and not compare_digest(key_check, check):
		raise ValueError('binding key changed')
	if tag not in bindings:
		candidate, ident = plan_capture(inventory, inventory, selected, fresh_catalog, device, observed_at, confirmed)
		bindings[tag] = ident
		return pack(candidate, bindings, check), ident
	doc = decode(inventory)
	ident = bindings[tag]
	item = next(i for i in doc['items'] if i['id'] == ident)
	# RP/アカウント等の変更や削除済み記録は自動で復帰させない。
	if item['presence'] != 'present' or (item['device'], item['rp_id'], item['service'], item['account']) != (device, selected.rp_id, selected.service, selected.account):
		raise ValueError('bound record changed; explicit review required')
	time = dict(value=observed_at, precision='second', source='host', confidence='estimated')
	validate_time(time)
	previous = item['times']['last_verified_at']
	if previous is not None and (previous['source'] != 'host' or previous['confidence'] != 'estimated' or observed_at < previous['value']):
		raise ValueError('observation clock or provenance changed')
	item['times']['last_verified_at'] = time
	return pack(encode(doc), bindings, check), ident


def plan_local_edit(local, expected, candidate):
	# 通常編集では照合対象の識別項目を変更しない。インポートとは区別する。
	if not isinstance(expected, bytes) or local != expected:
		raise ValueError('stale local inventory')
	old, bindings, key_check = unpack(local)
	_validate_bound_edit(decode(old), decode(candidate), bindings)
	return pack(candidate, bindings, key_check)


def _validate_bound_edit(before, after, bindings):
	before = {i['id']: i for i in before['items']}
	after = {i['id']: i for i in after['items']}
	for ident in bindings.values():
		if ident not in after or any(before[ident][k] != after[ident][k] for k in ('kind', 'source', 'device', 'rp_id', 'account', 'service')):
			raise ValueError('bound identity changed')


def plan_local_import(local, expected, inventory, confirmed):
	# 復元元が同じ名前・IDでも過去の照合表は再利用しない。
	if confirmed is not True or not isinstance(expected, bytes) or local != expected:
		raise ValueError('stale or unconfirmed import')
	unpack(local)
	return pack(inventory, {})


def plan_rebind(local, expected, record, key, device_identity, selected, fresh_catalog, device, observed_at, confirmed):
	# 復元・旧形式からの移行では、利用者が両方の記録を明示選択した場合だけ照合表を追加する。
	if confirmed is not True or not isinstance(expected, bytes) or local != expected or not isinstance(record, dict) or not isinstance(fresh_catalog, Catalog):
		raise ValueError('invalid or stale rebind selection')
	tag = binding_tag(key, device_identity, selected)
	inventory, bindings, key_check = unpack(local)
	check = hmac_new(key, b'KeyCore/Inventory/v1/key-check', sha256).hexdigest()
	if key_check is not None and not compare_digest(key_check, check):
		raise ValueError('binding key changed')
	doc = decode(inventory)
	item = next((i for i in doc['items'] if i['id'] == record.get('id')), None)
	if item is None or item != record or item['kind'] != 'fido2-discoverable' or item['source'] != 'device' or item['presence'] == 'removed':
		raise ValueError('selected record cannot be rebound')
	if tag in bindings or item['id'] in bindings.values():
		raise ValueError('already bound; explicit review required')
	if (item['device'], item['rp_id'], item['service'], item['account']) != (device, selected.rp_id, selected.service, selected.account):
		raise ValueError('selected record identity mismatch')
	# 明示再照合でも削除済み記録や初回確認・作成日時は変更しない。
	item['presence'] = 'present'
	bindings[tag] = item['id']
	candidate = pack(encode(doc), bindings, check)
	return plan_bound_capture(candidate, candidate, key, device_identity, selected, fresh_catalog, device, observed_at, confirmed)
