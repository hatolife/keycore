"""CTAPで確認したパスキーを明示的に台帳へ追加する候補生成。"""
from uuid import uuid4
from credential_catalog import Catalog, Credential
from credential_inventory import TIMES, decode, encode, validate_time


def plan_capture(inventory, expected, selected, fresh_catalog, device, observed_at, confirmed):
	# 同じ排他的な接続で取得した信頼済み内部カタログだけを受け取る。
	if confirmed is not True or not isinstance(expected, bytes) or expected != inventory or not isinstance(selected, Credential) or not isinstance(fresh_catalog, Catalog):
		raise ValueError('invalid or stale capture selection')
	matches = [item for item in fresh_catalog.credentials if item.credential_id == selected.credential_id]
	if len(matches) != 1 or matches[0] != selected:
		raise ValueError('selected credential changed')
	if not isinstance(observed_at, str):
		raise ValueError('missing observation time')
	# ホスト時計の正確性を保証せず、作成・登録日時へ流用しない。
	time = dict(value=observed_at, precision='second', source='host', confidence='estimated')
	validate_time(time)
	doc = decode(inventory)
	# 同名の記録が存在しても勝手に照合・更新・削除しない。
	item = dict(id=uuid4().hex, kind='fido2-discoverable', device=device, service=selected.service, rp_id=selected.rp_id, account=selected.account, comment='', source='device', presence='present', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES))
	item['times'].update(first_seen_at=time, last_verified_at=time)
	if doc['version'] >= 2:
		item['display_label'] = ''
	doc['items'].append(item)
	return encode(doc), item['id']
