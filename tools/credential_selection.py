"""接続と一覧の世代に限定した選択・削除準備。実機操作は行わない。"""
from dataclasses import dataclass, field
from secrets import token_hex
from threading import RLock
from credential_catalog import Catalog


class SelectionError(ValueError):
	pass


@dataclass(frozen=True, repr=False, eq=False)
class DeleteIntent:
	# Managerの再認証対象として使う一時識別子だけを持つ。
	target: str = field(default_factory=lambda: token_hex(32), init=False)


class CredentialSelection:
	def __init__(self):
		self._mutex = RLock()
		self._connection = None
		self._items = {}
		self._pending = None

	def invalidate(self):
		with self._mutex:
			self._connection = None
			self._items = {}
			self._pending = None

	def refresh(self, connection, catalog):
		# connectionは内部の接続世代オブジェクト。Board IDやUI入力は使用しない。
		with self._mutex:
			self.invalidate()
			if connection is None or not isinstance(catalog, Catalog):
				raise SelectionError('invalid catalog session')
			items = {}
			for credential in catalog.credentials:
				while True:
					handle = token_hex(16)
					if handle not in items: break
				items[handle] = credential
			rows = [dict(handle=handle, **credential.display()) for handle, credential in items.items()]
			self._connection, self._items = connection, items
			return rows

	def prepare_delete(self, connection, handle, confirmed):
		# 確認は削除準備に限り、利用者認証や物理承認の代替にはしない。
		with self._mutex:
			self._pending = None
			if self._connection is None or connection is not self._connection or confirmed is not True or not isinstance(handle, str) or handle not in self._items:
				raise SelectionError('invalid delete selection')
			intent = DeleteIntent()
			self._pending = (intent, self._items[handle])
			return intent

	def consume_delete(self, connection, intent, fresh_catalog):
		# 失敗を含め一度限りとし、再列挙後に元の一覧を使い回さない。
		with self._mutex:
			pending, current = self._pending, self._connection
			self.invalidate()
			if current is None or connection is not current or pending is None or intent is not pending[0] or not isinstance(fresh_catalog, Catalog):
				raise SelectionError('stale delete selection')
			selected = pending[1]
			matches = [item for item in fresh_catalog.credentials if item.credential_id == selected.credential_id]
			if len(matches) != 1 or matches[0] != selected:
				raise SelectionError('selected credential changed')
			# 内部呼出し側だけに返す。実削除は別途cm権限・再認証・必要な承認を確認する。
			return selected

	def consume_inventory(self, connection, handle, fresh_catalog, confirmed):
		# 台帳への取込みでも一覧の再利用や異なる接続への流用を拒否する。
		with self._mutex:
			current = self._connection
			selected = self._items.get(handle) if isinstance(handle, str) else None
			self.invalidate()
			if current is None or connection is not current or selected is None or confirmed is not True or not isinstance(fresh_catalog, Catalog):
				raise SelectionError('stale inventory selection')
			matches = [item for item in fresh_catalog.credentials if item.credential_id == selected.credential_id]
			if len(matches) != 1 or matches[0] != selected:
				raise SelectionError('selected credential changed')
			return selected
