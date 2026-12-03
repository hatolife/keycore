"""パスキー台帳のローカル付加情報編集。認証器やファイルには書き込まない。"""
from credential_inventory import PASSKEY_KINDS, decode, encode, label


def records(inventory):
	# 削除済み・未確認も台帳に残し、呼出し側で存在状態を表示する。
	return [item for item in decode(inventory)['items'] if item['kind'] in PASSKEY_KINDS]


def _selected(inventory, expected):
	# 選択時のレコード全体を比較し、同名や再登録先へ自動で付け替えない。
	doc = decode(inventory)
	if not isinstance(expected, dict) or not isinstance(expected.get('id'), str):
		raise ValueError('invalid selected record')
	for item in doc['items']:
		if item['id'] != expected['id']:
			continue
		if item['kind'] not in PASSKEY_KINDS or item != expected:
			raise ValueError('selected record changed')
		return doc, item
	raise ValueError('selected record not found')


def plan_comment(inventory, expected, comment):
	label(comment, 512)
	doc, item = _selected(inventory, expected)
	item['comment'] = comment
	return encode(doc)


def plan_label(inventory, expected, display_label):
	label(display_label, 128)
	doc, item = _selected(inventory, expected)
	# v1の読込みだけでは形式を変更せず、初回の明示ラベル設定でv2へ移行する。
	if doc['version'] == 1:
		if not display_label:
			return encode(doc)
		doc['version'] = 2
		for record in doc['items']:
			record['display_label'] = ''
	item['display_label'] = display_label
	return encode(doc)


def plan_metadata(inventory, expected, comment, display_label):
	# コメントとラベルの両方を検証してから、一つの変更候補を生成する。
	label(comment, 512)
	label(display_label, 128)
	doc, item = _selected(inventory, expected)
	if doc['version'] == 1 and display_label:
		doc['version'] = 2
		for record in doc['items']:
			record['display_label'] = ''
	item['comment'] = comment
	if doc['version'] >= 2:
		item['display_label'] = display_label
	return encode(doc)
