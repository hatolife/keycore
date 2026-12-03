"""標準CTAPのローカル試験用管理サービス。製品HTTPからは公開しない。"""
from credential_catalog import read_catalog
from credential_selection import CredentialSelection
from manager_access import Action


class DeleteOutcomeUnknown(RuntimeError):
	pass


class CredentialManagementService:
	# 接続単位の単一実行文脈専用。全FIDO操作と排他する内部コンテキストを受け取る。
	# open_cmは同一接続でPIN/UV・cm権限を取得する信頼済み内部プロバイダー。
	# consume_physicalは削除意図に拘束された新規物理承認を一度限り消費する。
	def __init__(self, access, exclusive, open_cm, consume_physical):
		self._access = access
		self._exclusive = exclusive
		self._open_cm = open_cm
		self._consume_physical = consume_physical
		self._connection = object()
		self._selection = CredentialSelection()
		self._epoch = None

	def invalidate(self):
		self._selection.invalidate()
		self._epoch = None

	def _current(self):
		try:
			if self._epoch is None or self._access.device_epoch() != self._epoch:
				raise PermissionError('stale credential session')
		except Exception:
			self.invalidate()
			raise

	def refresh(self):
		self.invalidate()
		with self._exclusive():
			epoch = self._access.device_epoch()
			catalog = read_catalog(self._open_cm())
			if self._access.device_epoch() != epoch:
				raise PermissionError('stale credential session')
		if self._access.device_epoch() != epoch:
			raise PermissionError('stale credential session')
		rows = self._selection.refresh(self._connection, catalog)
		self._epoch = epoch
		return dict(existing=catalog.existing, remaining=catalog.remaining, rows=rows)

	def prepare_delete(self, handle, confirmed):
		self._current()
		return self._selection.prepare_delete(self._connection, handle, confirmed)

	def delete(self, intent):
		# 削除の送信後は応答消失でも再送しない。結果不明なら利用者による再取得が必要。
		dispatched = False
		try:
			with self._exclusive():
				self._current()
				manager = self._open_cm()
				before = read_catalog(manager)
				selected = self._selection.consume_delete(self._connection, intent, before)
				self._current()
				if self._consume_physical(intent) is not True:
					raise PermissionError('fresh physical approval required')
				self._current()
				self._access.admit(Action.DELETE_PASSKEY, intent.target)
				dispatched = True
				manager.delete_cred(dict(type='public-key', id=selected.credential_id))
				after = read_catalog(manager)
				self._current()
				expected = {item.credential_id: item for item in before.credentials if item != selected}
				actual = {item.credential_id: item for item in after.credentials}
				if actual != expected or after.existing != before.existing - 1:
					raise DeleteOutcomeUnknown('credential deletion could not be verified')
				return dict(existing=after.existing, remaining=after.remaining, rows=after.display())
		except Exception:
			if dispatched:
				raise DeleteOutcomeUnknown('credential deletion could not be verified; refresh required') from None
			raise
		finally:
			self.invalidate()
