"""パスキー台帳のローカルコメント編集。認証器やファイルには書き込まない。"""
from credential_inventory import decode, encode, label

PASSKEY_KINDS = ('fido2-discoverable', 'fido2-nondiscoverable', 'u2f')


def records(inventory):
	# 削除済み・未確認も台帳に残し、呼出し側で存在状態を表示する。
	return [item for item in decode(inventory)['items'] if item['kind'] in PASSKEY_KINDS]


def plan_comment(inventory, expected, comment):
	# 選択時のレコード全体を比較し、同名や再登録先へ自動で付け替えない。
	label(comment, 512)
	doc = decode(inventory)
	if not isinstance(expected, dict) or not isinstance(expected.get('id'), str):
		raise ValueError('invalid selected record')
	for item in doc['items']:
		if item['id'] != expected['id']:
			continue
		if item['kind'] not in PASSKEY_KINDS or item != expected:
			raise ValueError('selected record changed')
		item['comment'] = comment
		return encode(doc)
	raise ValueError('selected record not found')
