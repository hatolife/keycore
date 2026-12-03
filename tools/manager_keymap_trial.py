"""Manager認証と一括設定HIDを接続するホスト側試験適用サービス。"""
from contextlib import contextmanager
from threading import Lock
from uuid import uuid4

from keymap_history import History
from keymap_trial import Trial, TrialError
from manager_access import Action
from save_client import SaveClient


class ManagerKeymapTrial:
	# clientと接続世代は上位の排他接続所有者から供給する。他の保存経路と同時使用しない。
	def __init__(self, access, client, history, connected):
		self._access = access
		self._client = client
		self._connected = connected
		self._epoch = access.device_epoch()
		self._history = access.run_local(Action.READ_LOCAL, lambda: History.decode(history))
		self._mutex = Lock()
		self._trial = None
		self._target = None
		self._token = 0
		self._save = SaveClient(client, self._session)
		self._require(Action.READ_DEVICE)

	def _session(self):
		try:
			return self._connected() is True and self._access.device_epoch() == self._epoch
		except (OSError, RuntimeError, ValueError):
			return False

	def _require(self, action):
		if not self._session():
			raise PermissionError('trial connection or authorization expired')
		self._access.admit(action)

	@contextmanager
	def _operation(self):
		# コールバックからの再入を含め、同時操作を待たずに拒否する。
		if not self._mutex.acquire(blocking=False):
			raise TrialError('trial operation busy')
		try:
			yield
		finally:
			self._mutex.release()

	def _idle(self):
		return self._trial is None or self._trial.state in ('restored', 'adopted')

	def _current(self):
		if self._trial is None:
			raise TrialError('no trial')
		return self._trial

	def snapshot(self):
		with self._operation():
			def read():
				self._require(Action.READ_DEVICE)
				return self._history.encode()
			return self._access.run_local(Action.READ_LOCAL, read)

	def stage(self, image, name, comment='', saved_at=None, evict=None):
		with self._operation():
			def edit():
				self._require(Action.EDIT_KEYMAP_RAM)
				if not self._idle():
					raise TrialError('finish or resolve previous trial first')
				return self._history.save(image, name, comment, saved_at, evict)
			return self._access.run_local(Action.EDIT_METADATA, edit)

	def start(self, revision):
		with self._operation():
			self._require(Action.EDIT_KEYMAP_RAM)
			if not self._idle():
				raise TrialError('finish or resolve previous trial first')
			trial = Trial(self._client, self._history, revision, self._session)
			self._trial = trial
			self._target = 'keymap-trial:' + uuid4().hex
			trial.start()
			return self._target

	def inspect(self):
		with self._operation():
			self._require(Action.READ_DEVICE)
			if self._idle():
				raise TrialError('no active trial to inspect')
			return self._current().inspect()

	def cancel(self):
		with self._operation():
			self._require(Action.EDIT_KEYMAP_RAM)
			self._current().cancel()
			self._target = None

	def adoption_target(self):
		with self._operation():
			self._require(Action.READ_DEVICE)
			if self._current().state != 'trial' or self._target is None:
				raise TrialError('trial is not eligible for adoption')
			return self._target

	def adopt(self, target, **poll_options):
		with self._operation():
			self._require(Action.EDIT_KEYMAP_RAM)
			trial = self._current()
			if trial.state != 'trial' or self._target is None or type(target) is not str or target != self._target:
				raise TrialError('stale adoption target')
			if self._token >= 0xffffffff:
				raise TrialError('save token exhausted')
			# 保存許可は試験ごとの対象に拘束し、一度だけ消費する。
			self._access.admit(Action.SAVE_KEYMAP, self._target)
			self._target = None
			self._token += 1
			return trial.adopt(self._save, self._token, **poll_options)

	def poll(self):
		with self._operation():
			return self._current().poll_adoption()

	def stop(self):
		with self._operation():
			return self._current().stop_adoption()
