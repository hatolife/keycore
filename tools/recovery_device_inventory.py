"""安定個体IDを持つ台帳v4の内部評価用codec。製品の読取り・出力には未接続。"""
import re
from credential_inventory import _decode, _encode, fields, validate as validate_legacy


def valid_device_id(value):
	return isinstance(value, str) and re.fullmatch(r'kc1-[0-9a-f]{32}', value) is not None and value != 'kc1-' + '0'*32


def validate(doc):
	if not isinstance(doc, dict) or type(doc.get('version')) is not int or doc['version'] != 4:
		validate_legacy(doc)
		return
	fields(doc, ('version', 'items', 'replacements', 'device_ids'))
	# 既存の項目・新旧関係の検証を共有する。新しい項目形式は追加しない。
	validate_legacy(dict(version=3, items=doc['items'], replacements=doc['replacements']))
	ids = {i['id'] for i in doc['items']}
	mapping = doc['device_ids']
	if not isinstance(mapping, dict) or len(mapping) > len(ids) or any(k not in ids or not valid_device_id(v) for k,v in mapping.items()):
		raise ValueError('invalid recovery device IDs')


def encode(doc):
	return _encode(doc, validate)


def decode(data):
	return _decode(data, validate)


def plan_associate_device_id(inventory, expected, selected, device_id, confirmed):
	# 認証済み内部サービスが同一個体・同一記録の新しい観測を確認した後にのみ呼ぶ。
	if confirmed is not True or not isinstance(expected, bytes) or inventory != expected or not isinstance(selected, dict) or not valid_device_id(device_id):
		raise ValueError('invalid or stale device association')
	doc = decode(inventory)
	item = next((i for i in doc['items'] if i['id'] == selected.get('id')), None)
	if item is None or item != selected or item['source'] != 'device' or item['presence'] != 'present':
		raise ValueError('selected device record changed')
	if doc['version'] == 1:
		for record in doc['items']:
			record['display_label'] = ''
	if doc['version'] < 3:
		doc['replacements'] = {}
	if doc['version'] < 4:
		doc['version'] = 4
		doc['device_ids'] = {}
	mapping = doc['device_ids']
	if item['id'] in mapping:
		if mapping[item['id']] != device_id:
			raise ValueError('device association changed')
		return inventory
	mapping[item['id']] = device_id
	return encode(doc)


def validate_association_transition(before, after):
	# 通常編集では対応表・個体関連付け済み記録の識別情報を変更しない。
	a,b = decode(before),decode(after)
	if a.get('device_ids') != b.get('device_ids'):
		raise ValueError('recovery device association changed')
	old,new = ({i['id']:i for i in doc['items']} for doc in (a,b))
	for ident in a.get('device_ids', {}):
		if ident not in new or any(old[ident][k] != new[ident][k] for k in ('kind','source','device','rp_id','account','service')):
			raise ValueError('associated record changed')
