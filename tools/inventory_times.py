"""利用者申告の日時編集。認証器の確認日時は変更しない。"""
from credential_inventory import decode, encode, validate_time


REPORTABLE_TIMES = ('created_at', 'registered_at')


def plan_reported_time(inventory, expected, field, value, precision=None, estimated=False):
	# 利用者入力から実機確認済みの日時を作らない。
	if field not in REPORTABLE_TIMES or type(estimated) is not bool or not isinstance(expected, dict):
		raise ValueError('invalid reported time selection')
	if value is None:
		if precision is not None or estimated:
			raise ValueError('invalid unknown time')
		candidate = None
	else:
		candidate = dict(value=value, precision=precision, source='user', confidence='estimated' if estimated else 'reported')
		validate_time(candidate)
	doc = decode(inventory)
	for item in doc['items']:
		if item['id'] != expected.get('id'):
			continue
		if item != expected:
			raise ValueError('selected record changed')
		previous = item['times'][field]
		if previous is not None and (previous['source'] != 'user' or previous['confidence'] == 'verified'):
			raise ValueError('cannot overwrite observed time')
		item['times'][field] = candidate
		return encode(doc)
	raise ValueError('selected record not found')
