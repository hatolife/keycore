"""キーボード設定の世代管理。永続化と暗号化は呼び出し側で行う。"""
import base64
import binascii
from dataclasses import dataclass
from datetime import datetime, timezone
import json
import struct
import zlib

from config_client import validate_action

LIMIT = 5
MAX_ACTIONS = 8192
MAX_IMAGE = 16 + 4 * MAX_ACTIONS
MAX_DOCUMENT = 256 * 1024


def geometry(image):
	# KCKM v1だけを受理し、認証情報や未知のモジュールを混在させない。
	if not isinstance(image, bytes) or not 20 <= len(image) <= MAX_IMAGE:
		raise ValueError('invalid image size')
	magic, version, layers, keys, board = struct.unpack_from('<4sBBHI', image)
	if magic != b'KCKM' or version != 1 or not board or not 1 <= layers <= 32 or not 1 <= keys or len(image) != 16 + 4 * layers * keys:
		raise ValueError('invalid image header')
	if zlib.crc32(image[:-4]) != struct.unpack_from('<I', image, len(image)-4)[0]:
		raise ValueError('invalid image CRC')
	if any(not validate_action(image[i:i+4], layers) for i in range(12, len(image)-4, 4)):
		raise ValueError('invalid image action')
	return board, keys, layers


def timestamp(value):
	# 保存日時はUTCの秒精度に統一する。日時を取得できない場合は保存しない。
	if not isinstance(value, str) or len(value) != 20 or not value.endswith('Z'):
		raise ValueError('invalid timestamp')
	d = datetime.strptime(value, '%Y-%m-%dT%H:%M:%SZ')
	if d.strftime('%Y-%m-%dT%H:%M:%SZ') != value:
		raise ValueError('invalid timestamp')
	return value


def now_utc():
	return datetime.now(timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')


def label(value, limit, required=False):
	if not isinstance(value, str) or len(value) > limit or (required and not value.strip()) or any(ord(c) < 32 or 0xd800 <= ord(c) <= 0xdfff for c in value):
		raise ValueError('invalid label')
	return value


@dataclass(frozen=True)
class Revision:
	id: int
	name: str
	comment: str
	saved_at: str
	image: bytes
	protected: bool = False


class History:
	# 機種・キー数・レイヤー数を固定する。個体の選択は上位Managerの責務とする。
	def __init__(self, initial, name='Initial', comment='', saved_at=None):
		self._geometry = geometry(initial)
		self._items = (Revision(1, label(name, 80, True), label(comment, 512), timestamp(now_utc() if saved_at is None else saved_at), initial),)
		self._active = 1
		self._next = 2

	@property
	def items(self):
		return self._items

	@property
	def active(self):
		return self._active

	def get(self, revision):
		if type(revision) is not int:
			raise ValueError('invalid revision ID')
		for item in self._items:
			if item.id == revision:
				return item
		raise ValueError('unknown revision')

	def check_image(self, image):
		if geometry(image) != self._geometry:
			raise ValueError('incompatible keymap')

	def save(self, image, name, comment='', saved_at=None, evict=None):
		# 内容が同じ場合は新世代を作らない。削除対象を勝手に選ばない。
		self.check_image(image)
		name, comment = label(name, 80, True), label(comment, 512)
		saved_at = timestamp(now_utc() if saved_at is None else saved_at)
		for item in self._items:
			if item.image == image:
				if evict is not None:
					raise ValueError('unnecessary eviction')
				return item.id
		items = self._items
		if len(items) == LIMIT:
			if evict is None:
				raise ValueError('history full; select an eviction explicitly')
			old = self.get(evict)
			if old.protected or old.id == self._active:
				raise ValueError('cannot evict protected or active revision')
			items = tuple(i for i in items if i.id != evict)
		elif evict is not None:
			raise ValueError('unnecessary eviction')
		if self._next >= 2**53:
			raise ValueError('revision ID exhausted')
		item = Revision(self._next, name, comment, saved_at, image)
		self._items = items + (item,)
		self._next += 1
		return item.id

	def activate(self, revision, verified_image):
		# デバイスへの適用と読み戻しが成功した後にだけ呼ぶ。
		if self.get(revision).image != verified_image:
			raise ValueError('readback mismatch')
		self._active = revision

	def protect(self, revision, enabled):
		item = self.get(revision)
		if type(enabled) is not bool:
			raise ValueError('invalid protection')
		self._items = tuple(Revision(i.id, i.name, i.comment, i.saved_at, i.image, enabled) if i == item else i for i in self._items)

	def diff(self, a, b):
		left, right = self.get(a).image, self.get(b).image
		keys = self._geometry[1]
		return [(i // keys, i % keys, left[12+4*i:16+4*i], right[12+4*i:16+4*i]) for i in range((len(left)-16)//4) if left[12+4*i:16+4*i] != right[12+4*i:16+4*i]]

	def encode(self):
		# 暗号化バックアップの内部データ。平文ファイルへの自動保存はしない。
		items = [dict(id=i.id, name=i.name, comment=i.comment, saved_at=i.saved_at, protected=i.protected, image=base64.b64encode(i.image).decode('ascii')) for i in self._items]
		return json.dumps(dict(version=1, active=self._active, next_id=self._next, items=items), ensure_ascii=False, separators=(',', ':')).encode('utf-8')

	@classmethod
	def decode(cls, data):
		# 不正な履歴を部分的に読み込まず、全項目を検査する。
		if not isinstance(data, bytes) or len(data) > MAX_DOCUMENT:
			raise ValueError('invalid history size')
		def unique(pairs):
			result = {}
			for key, value in pairs:
				if key in result:
					raise ValueError('duplicate field')
				result[key] = value
			return result
		try:
			doc = json.loads(data.decode('utf-8'), object_pairs_hook=unique)
			if not isinstance(doc, dict) or set(doc) != {'version','active','next_id','items'} or type(doc['version']) is not int or doc['version'] != 1:
				raise ValueError('invalid history schema')
			if not isinstance(doc['items'], list) or not 1 <= len(doc['items']) <= LIMIT:
				raise ValueError('invalid history count')
			items = []
			for i in doc['items']:
				if not isinstance(i, dict) or set(i) != {'id','name','comment','saved_at','protected','image'} or type(i['id']) is not int or not 1 <= i['id'] < 2**53 or type(i['protected']) is not bool or not isinstance(i['image'], str):
					raise ValueError('invalid revision schema')
				image = base64.b64decode(i['image'], validate=True)
				geometry(image)
				items.append(Revision(i['id'], label(i['name'],80,True), label(i['comment'],512), timestamp(i['saved_at']), image, i['protected']))
			ids = [i.id for i in items]
			if ids != sorted(set(ids)) or len({i.image for i in items}) != len(items) or type(doc['active']) is not int or doc['active'] not in ids or type(doc['next_id']) is not int or not ids[-1] < doc['next_id'] <= 2**53:
				raise ValueError('invalid history references')
			first = items[0]
			history = cls(first.image, first.name, first.comment, first.saved_at)
			for item in items:
				history.check_image(item.image)
			history._items, history._active, history._next = tuple(items), doc['active'], doc['next_id']
			return history
		except (TypeError, KeyError, UnicodeError, binascii.Error, RecursionError) as e:
			raise ValueError('invalid history') from e
