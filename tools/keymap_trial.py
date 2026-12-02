"""既存設定HIDを利用するRAM試験適用。Flashへの保存は行わない。"""
from keymap_history import geometry


class TrialError(RuntimeError):
	pass


class Trial:
	# sessionはボード接続を所有するManagerが失効を検出するためのコールバックとする。
	def __init__(self, client, history, revision, session):
		self._client = client
		self._session = session
		self._baseline = history.get(history.active).image
		self._candidate = history.get(revision).image
		self._board = geometry(self._baseline)[0]
		if self._baseline == self._candidate:
			raise TrialError('trial has no changes')
		self._state = 'ready'

	@property
	def state(self):
		return self._state

	def _read(self):
		if not self._session():
			raise TrialError('device session lost')
		image = bytes(self._client.dump(self._board))
		if not self._session() or geometry(image) != geometry(self._baseline):
			raise TrialError('device session or geometry changed')
		return image

	def _change(self, expected, target, success):
		# 変更前に照合する。別プロセスとの完全な原子的比較交換ではない。
		try:
			if self._read() != expected:
				raise TrialError('device settings changed; inspect before continuing')
			if not self._session():
				raise TrialError('device session lost')
			self._client.apply(target)
			if self._read() != target:
				raise TrialError('trial readback mismatch')
		except (OSError, RuntimeError, ValueError) as e:
			self._state = 'uncertain'
			raise TrialError('trial state uncertain; inspect without writing') from e
		self._state = success

	def start(self):
		if self._state != 'ready':
			raise TrialError('trial already started or needs inspection')
		self._change(self._baseline, self._candidate, 'trial')

	def inspect(self):
		# 通信が復旧しても自動書込みは行わない。元セッションを失った場合は再接続を上位で扱う。
		try:
			actual = self._read()
		except (OSError, RuntimeError, ValueError) as e:
			self._state = 'uncertain'
			raise TrialError('cannot verify current settings') from e
		if actual == self._baseline:
			self._state = 'restored'
		elif actual == self._candidate:
			self._state = 'trial'
		else:
			self._state = 'conflict'
		return self._state

	def cancel(self):
		if self._state != 'trial':
			raise TrialError('verify trial state before rollback')
		self._change(self._candidate, self._baseline, 'restored')

	def recovery_image(self):
		# 別セッションから復帰する場合に元設定を上位へ返す。自動適用はしない。
		return self._baseline
