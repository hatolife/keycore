"""既存設定HIDを利用するRAM試験適用。明示採用時だけ保存要求を行う。"""
from keymap_history import geometry
from save_workflow import SaveWorkflow


class TrialError(RuntimeError):
	pass


class Trial:
	# sessionはボード接続を所有するManagerが失効を検出するためのコールバックとする。
	def __init__(self, client, history, revision, session):
		self._history = history
		self._history_snapshot = history.encode()
		self._revision = revision
		self._save = None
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
		if self._state in ('saving', 'save-uncertain', 'adopted'):
			raise TrialError('RAM inspection cannot determine persistent save outcome')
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

	def adopt(self, save_client, token, **poll_options):
		# 明示採用のみ許可する。接続・履歴の排他は上位Managerの責務とする。
		if self._state != 'trial' or self._save is not None:
			raise TrialError('trial is not eligible for adoption')
		workflow = SaveWorkflow(save_client, **poll_options)
		if self._history.encode() != self._history_snapshot:
			raise TrialError('history changed before adoption')
		try:
			if self._read() != self._candidate:
				raise TrialError('trial image changed before adoption')
		except (OSError, RuntimeError, ValueError) as e:
			self._state = 'uncertain'
			raise TrialError('inspect trial before adoption') from e
		self._save = workflow
		self._state = 'saving'
		return self._save_result(workflow.start(self._board, token, self._candidate))

	def poll_adoption(self):
		# 保留中は照会だけを行い、再送やRAMの取消は行わない。
		if self._state != 'saving':
			return self._state
		if not self._session():
			self._save.stop()
			self._state = 'save-uncertain'
			return self._state
		return self._save_result(self._save.poll())

	def stop_adoption(self):
		if self._state == 'saving':
			self._save.stop()
			self._state = 'save-uncertain'
		return self._state

	def _save_result(self, result):
		if not self._session():
			self._save.stop()
			self._state = 'save-uncertain'
		elif result == 'pending':
			self._state = 'saving'
		elif result in ('saved', 'unchanged'):
			# 保存応答と同じ接続でのRAM読み戻しを両方確認してから履歴を変更する。
			try:
				actual = self._read()
				if actual != self._candidate or self._history.encode() != self._history_snapshot:
					raise TrialError('image or history changed after save')
				self._history.activate(self._revision, actual)
			except (OSError, RuntimeError, ValueError):
				self._state = 'save-uncertain'
			else:
				self._state = 'adopted'
		elif result in ('denied', 'busy', 'expired', 'conflict', 'invalid'):
			# 明示失敗時だけ取消可能にする。再度採用するには新しい試験操作が必要。
			self._state = 'trial'
		else:
			self._state = 'save-uncertain'
		return self._state

	@property
	def adoption_detail(self):
		if self._save is None:
			return None
		return self._save.detail

	def recovery_image(self):
		# 別セッションから復帰する場合に元設定を上位へ返す。自動適用はしない。
		return self._baseline
