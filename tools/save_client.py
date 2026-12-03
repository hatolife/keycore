"""任意の設定保存HID拡張。物理Flashへの接続はボード側の責務。"""
import struct
from config_client import Client, ProtocolError, DeviceStatusError, SIZE

SAVE_STATES = ('idle', 'pending', 'saved', 'unchanged', 'denied', 'busy', 'expired', 'conflict', 'invalid', 'storage-error', 'commit-uncertain')


class SaveUncertain(ProtocolError):
	pass


class SaveClient:
	# 接続を排他的に所有する上位層が同じ接続世代内で単調増加する要求番号を管理する。
	def __init__(self, client, session):
		self._client = client
		self._session = session
		self._last = 0
		self._board = None
		self._state = None

	def _exchange(self, op, board, token):
		if not self._session():
			raise SaveUncertain('device session lost; inspect before retrying')
		self._client.sequence = (self._client.sequence + 1) & 255
		packet = struct.pack('<BBBBIII', 1, op, self._client.sequence, 0, board, token, 0)
		response = self._client.exchange(packet)
		if not self._session() or len(response) != SIZE or response[:3] != packet[:3]:
			raise SaveUncertain('save response or session mismatch')
		if response[3]:
			if any(response[4:]):
				raise SaveUncertain('invalid save error response')
			raise DeviceStatusError(response[3])
		if response[4:12] != packet[4:12] or any(response[13:]) or response[12] >= len(SAVE_STATES):
			raise SaveUncertain('invalid save receipt')
		return SAVE_STATES[response[12]]

	def request(self, board, token, expected_image):
		# 予約前の読み戻し。デバイス側との原子的な比較交換ではない。
		if type(board) is not int or not 0 < board <= 0xffffffff or type(token) is not int or not self._last < token <= 0xffffffff:
			raise ValueError('invalid board or save receipt number')
		if self._state in ('pending', 'uncertain'):
			raise SaveUncertain('previous save has no confirmed result')
		if not self._session() or self._client.board_id() != board:
			raise ProtocolError('device or board changed')
		info = self._client.info()
		if not info['write_allowed'] or not info['idle']:
			raise ProtocolError('device not ready for save')
		if bytes(self._client.dump(board)) != bytes(expected_image):
			raise ProtocolError('save preflight readback mismatch')
		self._last, self._board, self._state = token, board, 'uncertain'
		try:
			state = self._exchange(9, board, token)
		except DeviceStatusError as e:
			# 未対応や明示的な拒否では予約されていない。再送はしない。
			if e.status in (1, 2, 3, 5):
				self._state = 'rejected'
				raise
			raise SaveUncertain('save request outcome uncertain') from e
		except (OSError, RuntimeError) as e:
			raise SaveUncertain('save request outcome uncertain; query receipt only') from e
		if state in ('idle', 'saved', 'unchanged', 'expired', 'conflict', 'storage-error', 'commit-uncertain'):
			raise SaveUncertain('unexpected initial receipt; inspect before retrying')
		self._state = state
		return state

	def status(self):
		if self._state is None or self._state == 'rejected':
			raise ProtocolError('no accepted or uncertain save request')
		try:
			state = self._exchange(10, self._board, self._last)
		except (OSError, RuntimeError) as e:
			self._state = 'uncertain'
			raise SaveUncertain('save outcome uncertain; do not retry automatically') from e
		# Idle/StorageError/CommitUncertainは物理Flashの状態を証明しない。
		if state in ('idle', 'storage-error', 'commit-uncertain'):
			self._state = 'uncertain'
		else:
			self._state = state
		return state
