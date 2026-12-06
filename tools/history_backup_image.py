"""SS44のKCH/KCE v1を検証する。暗号化済み文書の内側専用。"""
import base64
import binascii
import struct
import zlib

from config_client import validate_action
from keymap_history import geometry

BOARD = 0x53533434
IMAGE_BYTES = 1952
ENTRY_BYTES = 64 + IMAGE_BYTES
MAX_ENTRIES = 10


def require(condition):
	if not condition:
		raise ValueError('invalid SS44 history backup image')


def validate_kchi(data):
	# 内部KCKM/KCTDの機種・CRC・アクション・正規パディングを検査する。
	require(len(data) == IMAGE_BYTES)
	require(data[:8] == b'KCHI\x01\0\0\0')
	keymap_size, dance_size = struct.unpack_from('<II', data, 8)
	require(keymap_size == 896 and 16 <= dance_size <= 1040 and (dance_size - 16) % 32 == 0)
	require(geometry(data[16:912]) == (BOARD, 44, 5))
	dance = data[912:912+dance_size]
	require(dance[:12] == struct.pack('<4sBBHI', b'KCTD', 1, 5, 44, BOARD))
	require(zlib.crc32(dance[:-4]) == struct.unpack_from('<I', dance, dance_size-4)[0])
	require(not any(data[912+dance_size:]))
	previous = (-1, -1)
	for p in range(12, dance_size-4, 32):
		key, layer, reserved, count, mask, _ = struct.unpack_from('<HBBBBH', dance, p)
		require(key < 44 and layer < 5 and not reserved and 1 <= count <= 3 and mask < (1 << (count-1)))
		require(previous < (layer, key))
		previous = (layer, key)
		for i in range(6):
			action = dance[p+8+4*i:p+12+4*i]
			used = i < count or i == 3 or (i >= 4 and mask & (1 << (i-4)))
			require(validate_action(action, 5) and action[3] == 0 if used else not any(action))


def entry(data):
	require(len(data) == ENTRY_BYTES)
	ident, flags, length = struct.unpack_from('<IBB', data)
	require(ident and flags < 16 and not (flags & 2 and not flags & 1) and length <= 32)
	require(not any(data[6:8]) and not any(data[8+length:64]))
	try:
		name = data[8:8+length].decode('utf-8', errors='strict')
	except UnicodeError as error:
		raise ValueError('invalid history name') from error
	require(not any(ord(c) < 32 or 0x7f <= ord(c) <= 0x9f for c in name))
	validate_kchi(data[64:])
	return dict(id=ident, name=name, profile=bool(flags & 1), active=bool(flags & 2), protected=bool(flags & 4), recovery_required=bool(flags & 8))


def inspect_image(data, single=False):
	# 全項目を検証してから表示用メタデータだけを返す。
	require(isinstance(data, bytes))
	if single:
		require(len(data) == 16 + ENTRY_BYTES and data[:4] == b'KCE\x01')
		require(struct.unpack_from('<III', data, 4) == (BOARD, IMAGE_BYTES, 0))
		return dict(board=BOARD, items=[entry(data[16:])])
	require(len(data) == 32 + MAX_ENTRIES*ENTRY_BYTES and data[:4] == b'KCH\x01')
	board, revision, history, profiles, count, size, reserved = struct.unpack_from('<7I', data, 4)
	require(board == BOARD and revision and 1 <= count <= MAX_ENTRIES and size == IMAGE_BYTES and not reserved)
	require(1 <= profiles <= MAX_ENTRIES and history + profiles <= MAX_ENTRIES)
	require(not any(data[32+count*ENTRY_BYTES:]))
	items = [entry(data[32+i*ENTRY_BYTES:32+(i+1)*ENTRY_BYTES]) for i in range(count)]
	profile_count = sum(e['profile'] for e in items)
	require(len({e['id'] for e in items}) == count and sum(e['active'] for e in items) == 1)
	require(profile_count <= profiles and count-profile_count <= history)
	return dict(board=board, revision=revision, history_limit=history, profile_limit=profiles, items=items)


def inspect_section(value, single=False):
	# 旧文書と区別する版2の正規Base64フィールドだけを受理する。
	require(isinstance(value, dict) and set(value) == {'version', 'image'} and type(value['version']) is int and value['version'] == 2)
	encoded = value['image']
	size = 16 + ENTRY_BYTES if single else 32 + MAX_ENTRIES*ENTRY_BYTES
	require(isinstance(encoded, str) and len(encoded) == 4*((size+2)//3))
	try:
		data = base64.b64decode(encoded, validate=True)
	except (ValueError, binascii.Error) as error:
		raise ValueError('invalid history base64') from error
	require(base64.b64encode(data).decode('ascii') == encoded)
	return inspect_image(data, single)


def make_section(data, single=False):
	inspect_image(data, single)
	return dict(version=2, image=base64.b64encode(data).decode('ascii'))

def extract_entry(data, ident):
	# 全履歴の検証後、明示選択された1項目だけをKCEへ変換する。
	require(type(ident) is int and 1 <= ident <= 0xffffffff)
	info = inspect_image(data)
	for index, item in enumerate(info['items']):
		if item['id'] == ident:
			start = 32 + index*ENTRY_BYTES
			result = struct.pack('<4sIII', b'KCE\x01', BOARD, IMAGE_BYTES, 0) + data[start:start+ENTRY_BYTES]
			inspect_image(result, True)
			return result
	raise ValueError('unknown history entry')
