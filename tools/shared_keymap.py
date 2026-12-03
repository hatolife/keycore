"""公開許可済みKCKM v1の共有形式。ファイル・実機には書き込まない。"""
from dataclasses import dataclass
import json
import struct
import zlib

from config_client import validate_action
from keymap_history import geometry, MAX_ACTIONS

MAX_BYTES = 256 * 1024
FORMAT = 'keycore-shared-keymap'


def _mask(public, count):
	# 分類のない位置を公開可能とみなさない。
	if not isinstance(public, (list, tuple)) or len(public) != count or any(type(v) is not bool for v in public):
		raise ValueError('explicit public classification required')
	return tuple(public)


def _actions(image):
	return tuple(image[i:i+4] for i in range(12, len(image)-4, 4))


def _unique(pairs):
	result = {}
	for key, value in pairs:
		if key in result:
			raise ValueError('duplicate shared keymap field')
		result[key] = value
	return result


def export(image, public):
	# 機種IDと公開許可された通常アクション以外を持ち出さない。
	board, keys, layers = geometry(image)
	actions = _actions(image)
	public = _mask(public, len(actions))
	rows = [[list(actions[i]) if public[i] else None for i in range(start, start+keys)] for start in range(0, len(actions), keys)]
	header = json.dumps(dict(format=FORMAT, version=1, board=board, keys=keys, layers=layers), indent=2)
	row_text = ['    [' + ',\n     '.join(json.dumps(a, separators=(',', ':')) for a in row) + ']' for row in rows]
	data = (header[:-2] + ',\n  \"actions\": [\n' + ',\n'.join(row_text) + '\n  ]\n}\n').encode('ascii')
	# 最大構成でも読込み可能な形式だけを返す。
	if len(data) > MAX_BYTES:
		raise ValueError('shared keymap too large')
	return data


def decode(data):
	if not isinstance(data, bytes) or len(data) > MAX_BYTES:
		raise ValueError('invalid shared keymap size')
	try:
		doc = json.loads(data.decode('ascii'), object_pairs_hook=_unique)
		if not isinstance(doc, dict) or set(doc) != {'format', 'version', 'board', 'keys', 'layers', 'actions'} or doc['format'] != FORMAT or type(doc['version']) is not int or doc['version'] != 1:
			raise ValueError('invalid shared keymap format')
		board, keys, layers = doc['board'], doc['keys'], doc['layers']
		if any(type(v) is not int for v in (board, keys, layers)) or not 1 <= board <= 0xffffffff or not 1 <= keys <= 0xffff or not 1 <= layers <= 32 or keys*layers > MAX_ACTIONS:
			raise ValueError('invalid shared keymap geometry')
		rows = doc['actions']
		if not isinstance(rows, list) or len(rows) != layers:
			raise ValueError('invalid shared keymap layers')
		for row in rows:
			if not isinstance(row, list) or len(row) != keys:
				raise ValueError('invalid shared keymap keys')
			for action in row:
				if action is not None and (not isinstance(action, list) or not validate_action(action, layers)):
					raise ValueError('invalid shared keymap action')
		return doc
	except (UnicodeError, RecursionError, TypeError) as error:
		raise ValueError('invalid shared keymap') from error


@dataclass(frozen=True)
class ImportPlan:
	before: bytes
	after: bytes
	changed: tuple
	omitted: tuple
	protected: tuple


def plan_import(data, current, public):
	# 元の設定と適用候補を返すだけで、試験適用・保存は別の明示操作とする。
	board, keys, layers = geometry(current)
	old = _actions(current)
	public = _mask(public, len(old))
	doc = decode(data)
	if (doc['board'], doc['keys'], doc['layers']) != (board, keys, layers):
		raise ValueError('incompatible shared keymap')
	candidate = list(old)
	changed, omitted, protected = [], [], []
	for index, action in enumerate(a for row in doc['actions'] for a in row):
		position = (index // keys, index % keys)
		if action is None:
			omitted.append(position)
		elif not public[index]:
			protected.append(position)
		elif bytes(action) != old[index]:
			candidate[index] = bytes(action)
			changed.append(position)
	image = current[:12] + b''.join(candidate)
	image += struct.pack('<I', zlib.crc32(image))
	geometry(image)
	return ImportPlan(current, image, tuple(changed), tuple(omitted), tuple(protected))
