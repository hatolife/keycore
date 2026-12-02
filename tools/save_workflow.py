"""明示保存の一回限りの操作。接続所有者がSaveClientを供給する。"""
import math
import time


class SaveWorkflow:
	# 時刻は単調時計。通信自体のタイムアウトはトランスポートの責務とする。
	def __init__(self, client, *, timeout=30.0, interval=0.25, clock=time.monotonic):
		if not math.isfinite(timeout) or not math.isfinite(interval) or not 0 < interval <= timeout <= 30:
			raise ValueError('invalid save polling interval or timeout')
		self._client = client
		self._timeout = timeout
		self._interval = interval
		self._clock = clock
		self._state = 'ready'
		self._detail = None
		self._deadline = 0
		self._next = 0

	@property
	def state(self):
		return self._state

	@property
	def detail(self):
		return self._detail

	def _result(self, result):
		self._detail = result
		if result in ('pending', 'saved', 'unchanged', 'denied', 'busy', 'expired', 'conflict', 'invalid'):
			self._state = result
		else:
			self._state = 'uncertain'
		return self._state

	def _uncertain(self, detail):
		self._state = 'uncertain'
		self._detail = detail
		return self._state

	def start(self, board, token, expected_image):
		# 呼出し前に状態を変更し、例外や再入でも保存要求を繰り返さない。
		if self._state != 'ready':
			raise RuntimeError('save operation already started; inspect before retrying')
		self._state = 'requesting'
		self._deadline = self._clock() + self._timeout
		try:
			result = self._client.request(board, token, expected_image)
		except (OSError, RuntimeError, ValueError):
			return self._uncertain('request failed; inspect without resending')
		self._next = self._clock() + self._interval
		if result in ('saved', 'unchanged'):
			return self._uncertain('unexpected initial success')
		return self._result(result)

	def poll(self):
		# 保留時だけ同一SaveClientに照会する。別セッションへの再接続は行わない。
		if self._state != 'pending':
			return self._state
		now = self._clock()
		if now >= self._deadline:
			return self._uncertain('polling deadline reached')
		if now < self._next:
			return self._state
		self._state = 'querying'
		try:
			result = self._client.status()
		except (OSError, RuntimeError, ValueError):
			return self._uncertain('status failed; inspect without resending')
		self._next = self._clock() + self._interval
		return self._result(result)

	def stop(self):
		# ホストの照会停止は装置側の予約取消やFlash状態の証明ではない。
		if self._state == 'pending':
			return self._uncertain('polling stopped; device outcome unknown')
		return self._state
