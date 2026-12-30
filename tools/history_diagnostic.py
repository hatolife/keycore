"""SS44とSSS44の48KiB履歴診断HIDを読み取る。保存・設定変更は行わない。"""
from dataclasses import dataclass
import struct
from typing import Optional

from config_client import DeviceStatusError, ProtocolError, SIZE, STATUS

BOARD = 0x53533434
FG16 = 0x46473136
OP_HISTORY = 20
OP_HISTORY_ENTRY = 21
OP_HISTORY_NAME = 22
MAX_ENTRIES = 10
RESERVED_BYTES = 48 * 1024
LEGACY_BYTES = 8 * 1024
IMAGE_BYTES = 1952
BANK_BYTES = (RESERVED_BYTES - LEGACY_BYTES) // 2
SOURCES = ('invalid', 'empty', 'legacy', 'current')


@dataclass(frozen=True)
class CapacityEstimate:
	minimum_required_bytes: int
	minimum_remaining_bytes: int
	fixed_reserved_bytes: int
	fits: bool


def estimate_capacity(history, profiles):
	# KCHI v1の固定長画像とKCH v1管理情報、KCJの12Bとコミットページを用いる。
	if type(history) is not int or type(profiles) is not int or not 0 <= history <= 0xffffffff or not 1 <= profiles <= 0xffffffff:
		raise ValueError('invalid history limits')
	def align(value, unit):
		return ((value + unit - 1) // unit) * unit
	payload = 32 + (IMAGE_BYTES + 64) * (history + profiles)
	bank = align(align(payload + 12, 256) + 256, 4096)
	required = 2 * bank + LEGACY_BYTES
	return CapacityEstimate(required, max(0, RESERVED_BYTES - required), RESERVED_BYTES, history + profiles <= MAX_ENTRIES and bank <= BANK_BYTES)


@dataclass(frozen=True)
class HistoryDiagnostic:
	source: str
	ready: bool
	revision: Optional[int]
	history_limit: Optional[int]
	profile_limit: Optional[int]
	history_count: Optional[int]
	profile_count: Optional[int]
	max_entries: int = MAX_ENTRIES
	reserved_bytes: int = RESERVED_BYTES

	def capacity(self):
		if not self.ready:
			return None
		return estimate_capacity(self.history_limit, self.profile_limit)


def decode_diagnostic(response):
	# 応答の版・操作番号・受付番号の照合はクライアント側で済ませる。
	if not isinstance(response, bytes) or len(response) != SIZE or response[:2] != bytes((1, OP_HISTORY)) or response[3]:
		raise ProtocolError('invalid history diagnostic response')
	source, history, profiles, used_history, used_profiles, ready, maximum, kib = response[4:12]
	revision, = struct.unpack_from('<I', response, 12)
	if source >= len(SOURCES) or ready not in (0, 1) or maximum != MAX_ENTRIES or kib * 1024 != RESERVED_BYTES:
		raise ProtocolError('unsupported history diagnostic geometry')
	if source == 0:
		if ready:
			raise ProtocolError('invalid history source marked ready')
		# 異常時のキャッシュは確定状態として公開しない。
		return HistoryDiagnostic(SOURCES[source], False, None, None, None, None, None)
	if not profiles or history + profiles > maximum or used_history > history or used_profiles > profiles:
		raise ProtocolError('invalid history counts')
	if source == 1 and (revision or used_history or used_profiles):
		raise ProtocolError('invalid empty history state')
	if source == 2 and (revision != 1 or used_history or used_profiles != 1):
		raise ProtocolError('invalid legacy history state')
	if source == 3 and (not revision or not used_profiles):
		raise ProtocolError('invalid committed history state')
	if not ready:
		return HistoryDiagnostic(SOURCES[source], False, None, None, None, None, None)
	return HistoryDiagnostic(SOURCES[source], True, revision, history, profiles, used_history, used_profiles)


@dataclass(frozen=True)
class HistoryEntry:
	id: int
	profile: bool
	active: bool
	protected: bool
	recovery_required: bool
	name: str

	@property
	def removable(self):
		return not (self.active or self.protected or self.recovery_required)


@dataclass(frozen=True)
class HistoryListing:
	diagnostic: HistoryDiagnostic
	entries: tuple


def _entry_header(response, revision, index):
	if struct.unpack_from('<I', response, 4)[0] != revision or response[8:10] != bytes((index, 0)):
		raise ProtocolError('history entry address mismatch')
	ident, flags, length = struct.unpack_from('<IBB', response, 10)
	if not ident or flags & 0xf0 or (flags & 2 and not flags & 1) or length > 32:
		raise ProtocolError('invalid history entry metadata')
	return ident, flags, length


def _entry_name_part(response, revision):
	if struct.unpack_from('<I', response, 4)[0] != revision:
		raise ProtocolError('history name revision mismatch')
	return response[8:]


def _decode_name(data, length):
	if len(data) != 32 or any(data[length:]):
		raise ProtocolError('invalid history name padding')
	name = data[:length].decode('utf-8', errors='strict')
	if any(ord(c) < 32 or 0x7f <= ord(c) <= 0x9f for c in name):
		raise ProtocolError('invalid history name characters')
	return name


class HistoryDiagnosticClient:
	# 同じHID接続の排他的所有・接続世代通知は上位Managerの責務とする。
	def __init__(self, client, access, connected, *, board=BOARD):
		# 旧クライアントの機種を維持する。FG16は呼出し側の明示指定がある場合だけ照合する。
		if type(board) is not int or board not in (BOARD, FG16):
			raise ValueError('unsupported history board')
		self._board = board
		self._client = client
		self._access = access
		self._connected = connected
		self._epoch = access.device_epoch()

	def _require(self):
		if self._connected() is not True or self._access.device_epoch() != self._epoch:
			raise PermissionError('history diagnostic session lost')
		if self._client.faulted:
			raise ProtocolError('configuration client faulted')

	def _check_board(self):
		self._require()
		if self._client.board_id() != self._board:
			raise ProtocolError('history diagnostic board mismatch')

	def _exchange(self, op, payload, decode):
		self._require()
		self._client.sequence = (self._client.sequence + 1) & 255
		packet = bytes((1, op, self._client.sequence, 0)) + payload
		try:
			response = self._client.exchange(packet)
			self._require()
			if not isinstance(response, bytes) or len(response) != SIZE or response[:3] != packet[:3]:
				raise ProtocolError('invalid history response or request ID mismatch')
			if response[3]:
				if response[3] not in STATUS or any(response[4:]):
					raise ProtocolError('invalid history error response')
			else:
				return decode(response)
		except (OSError, RuntimeError, ValueError, TypeError) as e:
			self._client.faulted = True
			raise ProtocolError('history diagnostic uncertain; reconnect before reading') from e
		# 正常形式の拒否応答だけは通信異常と区別する。
		raise DeviceStatusError(response[3])

	def read(self):
		self._check_board()
		return self._exchange(OP_HISTORY, bytes(12), decode_diagnostic)

	def read_entries(self):
		# 先頭と末尾で確定済み改訂・件数を照合する。競合時は途中の一覧を返さない。
		self._check_board()
		before = self._exchange(OP_HISTORY, bytes(12), decode_diagnostic)
		if not before.ready or before.source == 'empty':
			return HistoryListing(before, ())
		entries = []
		try:
			for index in range(before.history_count + before.profile_count):
				payload = struct.pack('<IBB6x', before.revision, index, 0)
				ident, flags, length = self._exchange(OP_HISTORY_ENTRY, payload, lambda res: _entry_header(res, before.revision, index))
				name = bytearray()
				for part in range(4):
					payload = struct.pack('<IBB6x', before.revision, index, part)
					name.extend(self._exchange(OP_HISTORY_NAME, payload, lambda res: _entry_name_part(res, before.revision)))
				entries.append(HistoryEntry(ident, bool(flags & 1), bool(flags & 2), bool(flags & 4), bool(flags & 8), _decode_name(name, length)))
			if len({e.id for e in entries}) != len(entries) or sum(e.profile for e in entries) != before.profile_count or sum(e.active for e in entries) != 1:
				raise ProtocolError('inconsistent history listing')
		except DeviceStatusError:
			raise
		except (OSError, RuntimeError, ValueError, TypeError) as e:
			self._client.faulted = True
			raise ProtocolError('invalid history listing; reconnect before reading') from e
		after = self._exchange(OP_HISTORY, bytes(12), decode_diagnostic)
		if after != before:
			raise ProtocolError('history listing changed; refresh explicitly')
		return HistoryListing(before, tuple(entries))
