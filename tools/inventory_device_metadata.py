"""認証済み内部サービスから取得するPIN状態・OATH非秘密情報の台帳候補。"""
from uuid import uuid4
from credential_inventory import TIMES, decode, encode, label, validate_time


def plan_device_metadata(inventory, expected, kind, device, service, account, configured, observed_at, confirmed, selected=None):
	# 秘密値やOTPコードを受け取る引数を設けない。未確認時は呼び出さない。
	if confirmed is not True or not isinstance(expected, bytes) or inventory != expected or kind not in ('fido-pin', 'manager-pin', 'totp', 'hotp'):
		raise ValueError('invalid or stale observation')
	label(device, 128, True)
	label(service, 256)
	label(account, 256)
	pin = kind in ('fido-pin', 'manager-pin')
	if pin:
		if service or account or type(configured) is not bool:
			raise ValueError('invalid PIN observation')
	elif configured is not None or not account.strip():
		raise ValueError('invalid OATH observation')
	time = dict(value=observed_at, precision='second', source='host', confidence='estimated')
	validate_time(time)
	doc = decode(inventory)
	if selected is not None:
		if not isinstance(selected, dict):
			raise ValueError('invalid selected observation')
		item = next((i for i in doc['items'] if i['id'] == selected.get('id')), None)
		if item is None or item != selected or item['source'] != 'device' or (item['kind'], item['device'], item['service'], item['account']) != (kind, device, service, account):
			raise ValueError('selected observation changed')
		# 上位層が個体とOATHの固定IDを照合済みの場合のみ更新する。
		previous = item['times']['last_verified_at']
		if previous is not None and (previous['source'] != 'host' or previous['confidence'] != 'estimated' or observed_at < previous['value']):
			raise ValueError('observation clock or provenance changed')
	else:
		# PINはデバイス・方式単位。表示名の一致だけで既存記録を変更しない。
		if pin and any(i['kind'] == kind and i['device'] == device for i in doc['items']):
			raise ValueError('select existing PIN observation explicitly')
		item = dict(id=uuid4().hex, kind=kind, device=device, service=service, rp_id='', account=account, comment='', source='device', presence='unknown', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES))
		if doc['version'] >= 2:
			item['display_label'] = ''
		item['times']['first_seen_at'] = time
		doc['items'].append(item)
	item['pin_configured'] = configured
	item['presence'] = 'present' if not pin or configured else 'unknown'
	item['times']['last_verified_at'] = time
	return encode(doc), item['id']
