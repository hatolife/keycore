"""SS44のKCH/KCE v1/v2を検証する。暗号化済み文書の内側専用。"""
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
COMPLETE_IMAGE_BYTES = 3072
RESERVED = (1 << 18) | (1 << 20) | (1 << 21)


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


def validate_kcix(data):
	# SS44の現行予約キー・各モジュール上限を本体Codecと一致させる。
	if not data:
		return
	require(24 <= len(data) <= 1112 and data[4] in (1, 2, 3, 4, 5) and data[:12] == struct.pack('<4sBBBBI', b'KCIX', data[4], 44, 5, data[7], BOARD))
	nc, ns, nt, nr, term, macro, tapping = struct.unpack_from('<6BH', data, 12)
	require(nc <= 16 and ns <= 64 and nt <= 8 and nr <= 32 and 1 <= term <= 100 and (tapping == 0 if data[4] < 3 else 1 <= tapping <= 10000 if data[4] == 3 else tapping <= 10000) and (128 <= data[7] <= 228 if data[4] == 5 else 1 <= data[7] <= 100 if data[4] == 4 else data[7] == 0))
	require(len(data) == 24+16*nc+6*ns+8*nt+12*nr and zlib.crc32(data[:-4]) == struct.unpack_from('<I',data,len(data)-4)[0])
	p, used, combos = 20, RESERVED, []
	for _ in range(nc):
		keys, layers, usage, mods = struct.unpack_from('<QIBB',data,p)
		require(not any(data[p+14:p+16]) and keys < 1<<44 and 2 <= bin(keys).count('1') <= 4 and not keys & RESERVED and 1 <= layers <= 31 and 4 <= usage <= 223)
		require(not any(keys & k and layers & l for k,l in combos))
		combos.append((keys,layers)); used |= keys; p += 16
	multi = data[4] == 2 or (data[4] >= 3 and ns and macro == 64)
	if multi:
		require(ns and macro == 64)
	elif ns:
		require(macro < 44 and not used & (1<<macro)); used |= 1<<macro
	else:
		require(macro == 64)
	held, wait, slots = set(), 0, 0
	for _ in range(ns):
		op, usage, mods, zero, ms = struct.unpack_from('<BBBBH',data,p); p += 6
		if multi:
			if zero:
				require(not held and slots < 8 and zero <= 44 and not used & (1 << (zero-1)))
				used |= 1 << (zero-1); slots += 1; wait = 0
			require(slots)
		else:
			require(not zero)
		require(op <= 2)
		if op == 2:
			wait += ms; require(not (usage or mods) and 1 <= ms <= 5000 and wait <= 20000)
		else:
			require(not ms and (4 <= usage <= 223 or (not usage and mods)))
			key = (usage,mods)
			if op == 0:
				require(key not in held and len(held) < 8); held.add(key)
			else:
				require(key in held); held.remove(key)
	require(not held)
	for _ in range(nt):
		key, mods, layer, zero, timeout = struct.unpack_from('<BBBBI',data,p); p += 8
		require(not zero and key < 44 and (mods or layer) and layer < 5 and 1 <= timeout <= 60000 and not used & (1<<key)); used |= 1<<key
	for _ in range(nr):
		trigger, required, forbidden, suppress, replacement, mods, z1, z2, layers = struct.unpack_from('<8BI',data,p); p += 12
		require(not (z1 or z2) and 4 <= trigger <= 223 and 4 <= replacement <= 223 and required and not required & forbidden and not suppress & ~required and 1 <= layers <= 31)


def complete_image(parts, dance, ext):
	# KCKM/KCTDは既存検証器を再利用し、KCIXは独立して検証する。
	require(len(parts) == 896 and 16 <= len(dance) <= 1040 and len(ext) <= 1112)
	validate_kchi(struct.pack('<4sB3xII',b'KCHI',1,896,len(dance))+parts+dance+bytes(1040-len(dance)))
	validate_kcix(ext)
	return (struct.pack('<4sB3xIII4x',b'KCHI',2,896,len(dance),len(ext))+parts+dance+ext).ljust(COMPLETE_IMAGE_BYTES,b'\0')


def validate_complete_image(data):
	require(len(data) == COMPLETE_IMAGE_BYTES and data[:8] == b'KCHI\x02\0\0\0' and not any(data[20:24]))
	keymap, dance, ext = struct.unpack_from('<III',data,8)
	require(keymap == 896 and 16 <= dance <= 1040 and ext <= 1112)
	end = 24+keymap+dance+ext
	require(not any(data[end:]))
	require(complete_image(data[24:920],data[920:920+dance],data[920+dance:end]) == data)


def metadata(data):
	require(len(data) == 64)
	ident, flags, length = struct.unpack_from('<IBB', data)
	require(ident and flags < 16 and not (flags & 2 and not flags & 1) and length <= 32)
	require(not any(data[6:8]) and not any(data[8+length:64]))
	try:
		name = data[8:8+length].decode('utf-8', errors='strict')
	except UnicodeError as error:
		raise ValueError('invalid history name') from error
	require(not any(ord(c) < 32 or 0x7f <= ord(c) <= 0x9f for c in name))
	return dict(id=ident, name=name, profile=bool(flags & 1), active=bool(flags & 2), protected=bool(flags & 4), recovery_required=bool(flags & 8))


def entry(data):
	require(len(data) == ENTRY_BYTES)
	info = metadata(data[:64]); validate_kchi(data[64:]); return info


def entries(data, version, count, size):
	# v2は各レコードの長さを検査してから正規単一画像へ変換する。
	if version == 1:
		require(size == IMAGE_BYTES and not any(data[32+count*ENTRY_BYTES:]))
		return [data[32+i*ENTRY_BYTES:32+(i+1)*ENTRY_BYTES] for i in range(count)]
	require(version == 2 and 32 <= size <= len(data) and not any(data[size:]))
	result, p = [], 32
	for _ in range(count):
		require(p+64+896 <= size)
		m = data[p:p+64]; dance, ext = struct.unpack_from('<II',m,40)
		require(not any(m[48:]) and 16 <= dance <= 1040 and ext <= 1112)
		end = p+64+896+dance+ext; require(end <= size)
		m = m[:40]+bytes(24); metadata(m)
		result.append(m+complete_image(data[p+64:p+960],data[p+960:p+960+dance],data[p+960+dance:end])); p = end
	require(p == size)
	return result


def inspect_image(data, single=False):
	# 全項目を検証してから表示用メタデータだけを返す。
	require(isinstance(data, bytes) and len(data) >= 16)
	version = data[3]
	require(version in (1,2))
	if single:
		size = IMAGE_BYTES if version == 1 else COMPLETE_IMAGE_BYTES
		require(len(data) == 80+size and data[:3] == b'KCE')
		require(struct.unpack_from('<III', data, 4) == (BOARD, size, 0))
		info = metadata(data[16:80]); (validate_kchi if version == 1 else validate_complete_image)(data[80:])
		return dict(board=BOARD, items=[info])
	require(len(data) == 32 + MAX_ENTRIES*ENTRY_BYTES and data[:3] == b'KCH')
	board, revision, history, profiles, count, size, reserved = struct.unpack_from('<7I', data, 4)
	require(board == BOARD and revision and 1 <= count <= MAX_ENTRIES and not reserved)
	require(1 <= profiles <= MAX_ENTRIES and history + profiles <= MAX_ENTRIES)
	items = [entry(e) if version == 1 else metadata(e[:64]) for e in entries(data,version,count,size)]
	profile_count = sum(e['profile'] for e in items)
	require(len({e['id'] for e in items}) == count and sum(e['active'] for e in items) == 1)
	require(profile_count <= profiles and count-profile_count <= history)
	return dict(board=board, revision=revision, history_limit=history, profile_limit=profiles, items=items)


def inspect_section(value, single=False):
	# 旧文書と区別する版2の正規Base64フィールドだけを受理する。
	require(isinstance(value, dict) and set(value) == {'version', 'image'} and type(value['version']) is int and value['version'] == 2)
	encoded = value['image']
	sizes = (16+ENTRY_BYTES,80+COMPLETE_IMAGE_BYTES) if single else (32+MAX_ENTRIES*ENTRY_BYTES,)
	require(isinstance(encoded, str) and len(encoded) in {4*((size+2)//3) for size in sizes})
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
			version = data[3]
			selected = entries(data,version,len(info['items']),struct.unpack_from('<I',data,24)[0])[index]
			result = struct.pack('<4sIII', b'KCE'+bytes([version]), BOARD, len(selected)-64, 0) + selected
			inspect_image(result, True)
			return result
	raise ValueError('unknown history entry')
