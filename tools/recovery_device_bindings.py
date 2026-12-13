"""安定個体IDを既存の認証済み照合表へ結合する内部評価用保存候補。"""
from hashlib import sha256
from hmac import compare_digest, new as hmac_new
from credential_catalog import Catalog
from credential_inventory import label
from inventory_bindings import _pack, _unpack, _validate_bound_edit, binding_tag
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
