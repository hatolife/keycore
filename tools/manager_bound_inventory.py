"""本体保存用台帳の認証付きRAMサービス。実Flash I/Oは上位層が担当する。"""
from credential_inventory import plan_recovery, plan_replacement
from credential_selection import CredentialSelection
from inventory_bindings import MAX_LOCAL_BYTES, pack, unpack, plan_bound_capture, plan_local_edit
from inventory_device_metadata import plan_device_metadata
from inventory_times import plan_reported_time
from manager_access import Action
from passkey_metadata import plan_metadata


class ManagerBoundInventory:
	def __init__(self, access, local, capacity):
		if type(capacity) is not int or not 1 <= capacity <= MAX_LOCAL_BYTES:
			raise ValueError('invalid inventory capacity')
		inventory, bindings, key_check = unpack(local)
		self._access = access
		self._capacity = capacity
		self._local = self._check(pack(inventory, bindings, key_check))
		self._selection = CredentialSelection()
		self._pending = None
		self._revision = 0

	def _check(self, candidate):
		if len(candidate) > self._capacity:
			raise ValueError('inventory storage capacity exceeded')
		return candidate

	def snapshot(self):
		# UI/バックアップ側へは台帳のみ返し、照合表を渡さない。
		return self._access.run_local(Action.READ_LOCAL, lambda: unpack(self._local)[0])

	def storage_candidate(self):
		# 信頼済み保存サービス専用。HTTP応答やバックアップへ転送しない。
		return self._access.run_local(Action.READ_LOCAL, lambda: self._local)

	def clear_selection(self):
		# 上位層の切断・ロック通知で選択を失効させる。
		self._pending = None
		self._selection.invalidate()

	def begin_capture(self, connection, device_identity, catalog):
		def begin():
			self._pending = None
			self._selection.invalidate()
			epoch = self._access.device_epoch()
			if not isinstance(device_identity, bytes) or len(device_identity) != 32 or not any(device_identity):
				raise ValueError('invalid verified device identity')
			rows = self._selection.refresh(connection, catalog)
			self._pending = (epoch, device_identity, self._revision)
			return rows
		return self._access.run_local(Action.READ_LOCAL, begin)

	def capture(self, connection, device_identity, handle, catalog, key, device, observed_at, confirmed):
		def edit():
			pending, self._pending = self._pending, None
			if pending != (self._access.device_epoch(), device_identity, self._revision):
				self._selection.invalidate()
				raise ValueError('stale capture selection')
			selected = self._selection.consume_inventory(connection, handle, catalog, confirmed)
			candidate, ident = plan_bound_capture(self._local, self._local, key, device_identity, selected, catalog, device, observed_at, confirmed)
			self._local = self._check(candidate)
			self._revision += 1
			return ident
		return self._access.run_local(Action.EDIT_METADATA, edit)

	def _edit(self, operation):
		def edit():
			inventory, _, _ = unpack(self._local)
			candidate = operation(inventory)
			self._local = self._check(plan_local_edit(self._local, self._local, candidate))
			self._revision += 1
		self._access.run_local(Action.EDIT_METADATA, edit)

	def edit_metadata(self, expected, comment, display_label):
		self._edit(lambda inventory: plan_metadata(inventory, expected, comment, display_label))

	def edit_reported_time(self, expected, field, value, precision=None, estimated=False):
		self._edit(lambda inventory: plan_reported_time(inventory, expected, field, value, precision, estimated))

	def edit_recovery(self, expected, recovery):
		self._edit(lambda inventory: plan_recovery(inventory, expected, recovery))

	def edit_replacement(self, expected, old, new, remove=False):
		self._edit(lambda inventory: plan_replacement(inventory, expected, old, new, remove))

	def observe_device_metadata(self, expected, epoch, **observation):
		# 個体・固定ID・選択対象の照合は信頼済み内部サービスが済ませる。
		def edit():
			if type(epoch) is not int or epoch != self._access.device_epoch():
				raise ValueError('stale device observation')
			inventory, _, _ = unpack(self._local)
			candidate, ident = plan_device_metadata(inventory, expected, **observation)
			self._local = self._check(plan_local_edit(self._local, self._local, candidate))
			self._revision += 1
			return ident
		return self._access.run_local(Action.EDIT_METADATA, edit)
