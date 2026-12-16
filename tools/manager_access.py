"""Manager内部の権限状態。OS認証とデバイス操作は呼出し側の責務。"""
from enum import Enum, auto
from math import isfinite
from threading import RLock
from time import monotonic


class Action(Enum):
	READ_LOCAL = auto()
	EDIT_METADATA = auto()
	READ_DEVICE = auto()
	EDIT_KEYMAP_RAM = auto()
	SAVE_KEYMAP = auto()
	DELETE_PASSKEY = auto()
	CHANGE_PIN = auto()
	EXPORT_BACKUP = auto()
	IMPORT_BACKUP = auto()
	CREATE_PC_VAULT = auto()
	USE_PC_ITEM = auto()


DEVICE = frozenset((Action.READ_DEVICE, Action.EDIT_KEYMAP_RAM, Action.SAVE_KEYMAP, Action.DELETE_PASSKEY, Action.CHANGE_PIN, Action.CREATE_PC_VAULT, Action.USE_PC_ITEM))
CRITICAL = frozenset((Action.SAVE_KEYMAP, Action.DELETE_PASSKEY, Action.CHANGE_PIN, Action.EXPORT_BACKUP, Action.IMPORT_BACKUP, Action.CREATE_PC_VAULT, Action.USE_PC_ITEM))


class ManagerAccess:
	def __init__(self, verify, clock=monotonic):
		# 認証結果は信頼された内部プロバイダーだけから受け取る。
		self._verify = verify
		self._clock = clock
		self._mutex = RLock()
		self._epoch = 0
		self._attempt = 0
		self._deadline = None
		self._grant = None
		self._connected = False
		self._last = None

	def _invalidate(self):
		self._epoch += 1
		self._attempt += 1
		self._deadline = None
		self._grant = None

	def _now(self):
		now = self._clock()
		if type(now) not in (int, float) or not isfinite(now) or (self._last is not None and now < self._last):
			self._invalidate()
			raise PermissionError('invalid session clock')
		self._last = now
		if self._deadline is not None and now >= self._deadline:
			self._invalidate()
		return now

	def lock(self):
		with self._mutex:
			self._invalidate()

	def connection_changed(self, connected):
		if type(connected) is not bool:
			raise ValueError('invalid connection state')
		with self._mutex:
			# 同じ機種・同じ状態でも接続世代が変化したら再認証を要求する。
			self._invalidate()
			self._connected = connected

	def _require(self, action):
		if not isinstance(action, Action) or self._deadline is None or (action in DEVICE and not self._connected):
			raise PermissionError('operation not authorized')

	@staticmethod
	def _target(target):
		if not isinstance(target, str) or not 1 <= len(target) <= 256 or not target.strip() or any(ord(c) < 32 or 0xd800 <= ord(c) <= 0xdfff for c in target):
			raise ValueError('invalid operation target')

	def _authenticate(self, action=None, target=None):
		with self._mutex:
			start = self._now()
			if action is None:
				self._invalidate()
			else:
				self._require(action)
				self._grant = None
			self._attempt += 1
			epoch, attempt = self._epoch, self._attempt
		# OSの認証待ちの間もロック・切断通知を受け付ける。
		try:
			verified = self._verify(action, target) is True
		except Exception:
			verified = False
		with self._mutex:
			now = self._now()
			if not verified or epoch != self._epoch or attempt != self._attempt or now - start >= 120:
				raise PermissionError('authentication not accepted')
			if action is None:
				self._deadline = now + 300
			else:
				self._require(action)
				self._grant = (action, target, min(now + 30, self._deadline))

	def unlock(self):
		self._authenticate()

	def reauthenticate(self, action, target):
		if not isinstance(action, Action) or action not in CRITICAL:
			raise ValueError('not a critical operation')
		self._target(target)
		self._authenticate(action, target)

	def admit(self, action, target=None):
		# 入場判定であり、実I/Oの取消しやデバイス側PIN/物理承認を代替しない。
		with self._mutex:
			now = self._now()
			self._require(action)
			if action not in CRITICAL:
				return
			grant, self._grant = self._grant, None
			self._target(target)
			if grant is None or grant[:2] != (action, target) or now >= grant[2]:
				raise PermissionError('fresh operation authentication required')

	def run_local(self, action, operation):
		# 信頼された短いRAM内処理だけを権限判定と同じ排他区間で実行する。
		if action not in (Action.READ_LOCAL, Action.EDIT_METADATA):
			raise PermissionError('not a local memory operation')
		with self._mutex:
			self.admit(action)
			return operation()

	def device_epoch(self):
		# 信頼済み内部サービスで選択時と実行時の認証・接続世代を比較する。
		with self._mutex:
			self.admit(Action.READ_DEVICE)
			return self._epoch

	def run_vault(self, action, target, transform, deliver):
		"""PC保管庫専用。再認証を一度消費し、低速なKDF中もロック通知を受け付ける。"""
		if action not in (Action.CREATE_PC_VAULT, Action.USE_PC_ITEM) or not callable(transform) or not callable(deliver):
			raise PermissionError('invalid vault operation')
		with self._mutex:
			grant = self._grant
			self.admit(action, target)
			epoch, attempt, deadline = self._epoch, self._attempt, grant[2]
		result = None
		try:
			result = transform()
			if type(result) is not bytearray or not result:
				raise PermissionError('invalid vault result')
			# 配送は同期・短時間の借用。ログや別の非同期要求へ転送しない。
			with self._mutex:
				now = self._now()
				self._require(action)
				if self._epoch != epoch or self._attempt != attempt or now >= deadline:
					raise PermissionError('stale vault operation')
				deliver(result)
		finally:
			if type(result) is bytearray:
				result[:] = bytes(len(result))

	def run_local_critical(self, action, target, operation):
		# インポート・エクスポートの短いRAM処理のみ、再認証の消費と同じ排他区間で行う。
		if action not in (Action.IMPORT_BACKUP, Action.EXPORT_BACKUP):
			raise PermissionError('not a local backup operation')
		with self._mutex:
			self.admit(action, target)
			return operation()
