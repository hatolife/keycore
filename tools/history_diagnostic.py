"""SS44の48KiB履歴診断HIDを読み取る。保存・設定変更は行わない。"""
from dataclasses import dataclass
import struct
from typing import Optional

from config_client import DeviceStatusError, ProtocolError, SIZE, STATUS

BOARD = 0x53533434
OP_HISTORY = 20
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


class HistoryDiagnosticClient:
	# 同じHID接続の排他的所有・接続世代通知は上位Managerの責務とする。
	def __init__(self, client, access, connected):
		self._client = client
		self._access = access
		self._connected = connected
		self._epoch = access.device_epoch()

	def _require(self):
		if self._connected() is not True or self._access.device_epoch() != self._epoch:
			raise PermissionError('history diagnostic session lost')
		if self._client.faulted:
			raise ProtocolError('configuration client faulted')

	def read(self):
		self._require()
		if self._client.board_id() != BOARD:
			raise ProtocolError('history diagnostic requires SS44')
		self._require()
		self._client.sequence = (self._client.sequence + 1) & 255
		packet = bytes((1, OP_HISTORY, self._client.sequence, 0)) + bytes(12)
		try:
			response = self._client.exchange(packet)
			self._require()
			if not isinstance(response, bytes) or len(response) != SIZE or response[:3] != packet[:3]:
				raise ProtocolError('invalid history response or request ID mismatch')
			if response[3]:
				if response[3] not in STATUS or any(response[4:]):
					raise ProtocolError('invalid history error response')
			else:
				return decode_diagnostic(response)
		except (OSError, RuntimeError, ValueError, TypeError) as e:
			self._client.faulted = True
			raise ProtocolError('history diagnostic uncertain; reconnect before reading') from e
		# 正常形式の拒否応答だけは通信異常と区別する。
		raise DeviceStatusError(response[3])
