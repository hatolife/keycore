"""安定個体IDを既存の認証済み照合表へ結合する内部評価用保存候補。"""
from hashlib import sha256
from hmac import compare_digest, new as hmac_new
from credential_catalog import Catalog
from credential_inventory import decode as legacy_decode, encode as legacy_encode, label
from inventory_bindings import _pack, _unpack, _validate_bound_edit, binding_tag, pack as legacy_pack, unpack as legacy_unpack, plan_rebind as legacy_plan_rebind, plan_bound_capture as legacy_plan_bound_capture
from recovery_device_inventory import decode, encode, plan_associate_device_id, valid_device_id, validate_association_transition


def pack(local_inventory, bindings, key_check=None):
	return _pack(local_inventory, bindings, key_check, decode)


def unpack(local):
	return _unpack(local, encode, decode)


def plan_bound_device_association(local, expected, key, device_identity, recovery_id, record, selected, fresh_catalog, device, confirmed):
	# 認証済み同一接続・排他区間の保護保存から両個体IDを取得し、確定前にも許可を再確認する契約とする。
	if confirmed is not True or not isinstance(expected, bytes) or local != expected or not isinstance(record, dict) or not isinstance(fresh_catalog, Catalog) or not valid_device_id(recovery_id):
		raise ValueError('invalid or stale device association')
	label(device, 128, True)
	tag = binding_tag(key, device_identity, selected)
	matches = [c for c in fresh_catalog.credentials if c.credential_id == selected.credential_id]
	if len(matches) != 1 or matches[0] != selected:
		raise ValueError('selected credential changed')
	inventory, bindings, key_check = unpack(local)
	check = hmac_new(key, b'KeyCore/Inventory/v1/key-check', sha256).hexdigest()
	if key_check is None or not compare_digest(key_check, check) or tag not in bindings:
		raise ValueError('missing or changed credential binding')
	doc = decode(inventory)
	ident = bindings[tag]
	item = next(i for i in doc['items'] if i['id'] == ident)
	if item != record or item['presence'] != 'present' or (item['rp_id'], item['service'], item['account']) != (selected.rp_id, selected.service, selected.account):
		raise ValueError('bound record changed')
	known = doc.get('device_ids', {}).get(ident)
	# 未対応の旧記録は既存表示名も一致させる。既知個体は名前変更だけでは不一致にしない。
	if (known is None and item['device'] != device) or (known is not None and known != recovery_id):
		raise ValueError('device association changed')
	candidate = plan_associate_device_id(inventory, inventory, item, recovery_id, True)
	if candidate == inventory:
		return local
	# 照合表・鍵確認値・他の記録を変えず、同じ保存候補として返す。
	return pack(candidate, bindings, key_check)


def plan_local_edit(local, expected, candidate):
	# 通常編集で個体対応表と既存照合対象を変更しない。
	if not isinstance(expected, bytes) or local != expected:
		raise ValueError('stale local inventory')
	old, bindings, check = unpack(local)
	validate_association_transition(old, candidate)
	_validate_bound_edit(decode(old), decode(candidate), bindings)
	return pack(candidate, bindings, check)


def plan_local_import(local, expected, inventory, confirmed):
	# 完全性検証済みの公開台帳だけを受け取り、移行元の内部照合表を復元しない。
	if confirmed is not True or not isinstance(expected, bytes) or local != expected:
		raise ValueError('stale or unconfirmed import')
	unpack(local)
	return pack(inventory, {})


def plan_detach_bindings(local, expected, old_key, confirmed):
	# 再鍵化で旧DEK由来の照合表を外す候補だけを生成する。永続確定や再照合は別操作とする。
	if not isinstance(expected, bytes) or local != expected or not isinstance(old_key, bytes) or len(old_key) != 32 or not any(old_key):
		raise ValueError('invalid or stale rekey selection')
	inventory, bindings, check = unpack(local)
	if not bindings:
		return local
	if confirmed is not True or not compare_digest(check, hmac_new(old_key, b'KeyCore/Inventory/v1/key-check', sha256).hexdigest()):
		raise ValueError('unconfirmed or mismatched rekey')
	return pack(inventory, {})


def plan_known_device_rebind(local, expected, record, key, device_identity, recovery_id, selected, fresh_catalog, device, observed_at, confirmed):
	# 再鍵化・復元後の既知個体だけを明示再照合する。未対応の旧記録を名前から推定しない。
	if confirmed is not True or not isinstance(expected, bytes) or local != expected or not isinstance(record, dict) or not valid_device_id(recovery_id):
		raise ValueError('invalid or stale recovery rebind')
	label(device, 128, True)
	inventory, bindings, check = unpack(local)
	doc = decode(inventory)
	ident = record.get('id')
	if not isinstance(ident, str) or doc['version'] != 4 or doc['device_ids'].get(ident) != recovery_id:
		raise ValueError('unknown or different recovery device')
	item = next((i for i in doc['items'] if i['id'] == ident), None)
	if item is None or item != record:
		raise ValueError('selected record changed')
	# 既存の再照合規則を共有するため、検証済みv3相当部分だけを内部で借用する。
	# 実個体IDを照合済みなので表示名変更を許容するが、保存した表示名は書き換えない。
	legacy = legacy_pack(legacy_encode(dict(version=3, items=doc['items'], replacements=doc['replacements'])), bindings, check)
	candidate, rebound = legacy_plan_rebind(legacy, legacy, record, key, device_identity, selected, fresh_catalog, item['device'], observed_at, confirmed)
	if rebound != ident:
		raise ValueError('rebound record changed')
	updated, new_bindings, new_check = legacy_unpack(candidate)
	result = legacy_decode(updated)
	result['version'] = 4
	result['device_ids'] = doc['device_ids']
	public = encode(result)
	validate_association_transition(inventory, public)
	return pack(public, new_bindings, new_check), ident


def plan_bound_device_capture(local, expected, key, device_identity, recovery_id, selected, fresh_catalog, device, observed_at, confirmed):
	# 同一認証済み接続の新しい観測を前提とし、未知の旧記録を自動関連付けしない。
	if confirmed is not True or not isinstance(expected, bytes) or local != expected or not isinstance(fresh_catalog, Catalog) or not valid_device_id(recovery_id):
		raise ValueError('invalid or stale recovery capture')
	label(device, 128, True)
	tag = binding_tag(key, device_identity, selected)
	inventory, bindings, check = unpack(local)
	doc = decode(inventory)
	mapping = doc.get('device_ids', {})
	ident = bindings.get(tag)
	name = device
	if ident is not None:
		if mapping.get(ident) != recovery_id:
			raise ValueError('unassociated or different recovery device')
		item = next(i for i in doc['items'] if i['id'] == ident)
		# 既知個体の表示名変更では保存済み表示名を上書きしない。
		name = item['device']
	legacy = inventory
	if doc['version'] == 4:
		legacy = legacy_encode(dict(version=3, items=doc['items'], replacements=doc['replacements']))
	base = legacy_pack(legacy, bindings, check)
	candidate, captured = legacy_plan_bound_capture(base, base, key, device_identity, selected, fresh_catalog, name, observed_at, confirmed)
	updated, new_bindings, new_check = legacy_unpack(candidate)
	result = legacy_decode(updated)
	if ident is None:
		if captured in {i['id'] for i in doc['items']}:
			raise ValueError('duplicate captured record')
	elif captured != ident:
		raise ValueError('captured record changed')
	if result['version'] == 1:
		for item in result['items']:
			item['display_label'] = ''
	if result['version'] < 3:
		result['replacements'] = {}
	result['version'] = 4
	result['device_ids'] = dict(mapping)
	result['device_ids'][captured] = recovery_id
	return pack(encode(result), new_bindings, new_check), captured
