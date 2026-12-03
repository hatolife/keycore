"""本体保存用台帳の認証付きRAMサービス。実Flash I/Oは上位層が担当する。"""
from hashlib import sha256
from secrets import token_hex
from hmac import compare_digest, new as hmac_new
from credential_inventory import decode, plan_recovery, plan_replacement
from credential_selection import CredentialSelection
from inventory_bindings import MAX_LOCAL_BYTES, binding_tag, pack, unpack, plan_bound_capture, plan_local_edit, plan_local_import, plan_rebind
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
		self._import_pending = None
		self._export_pending = None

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
		self._import_pending = None
		self._export_pending = None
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

	def capture(self, connection, device_identity, handle, catalog, key, device, observed_at, confirmed, *, comment=None, display_label=None):
		def edit():
			pending, self._pending = self._pending, None
			if pending != (self._access.device_epoch(), device_identity, self._revision):
				self._selection.invalidate()
				raise ValueError('stale capture selection')
			selected = self._selection.consume_inventory(connection, handle, catalog, confirmed)
			candidate, ident = plan_bound_capture(self._local, self._local, key, device_identity, selected, catalog, device, observed_at, confirmed)
			# 明示された付加情報も同じ保存候補へ反映し、失敗時は観測日時も更新しない。
			if comment is not None or display_label is not None:
				inventory, _, _ = unpack(candidate)
				item = next(i for i in decode(inventory)['items'] if i['id'] == ident)
				candidate = plan_local_edit(candidate, candidate, plan_metadata(inventory, item, comment, display_label))
			self._local = self._check(candidate)
			self._revision += 1
			return ident
		return self._access.run_local(Action.EDIT_METADATA, edit)

	def resolve(self, connection, device_identity, handle, catalog, key, device, confirmed):
		def read():
			# 照合だけでは記録や日時を変更しない。選択は一度限りとする。
			pending, self._pending = self._pending, None
			if pending != (self._access.device_epoch(), device_identity, self._revision):
				self._selection.invalidate()
				raise ValueError('stale capture selection')
			selected = self._selection.consume_inventory(connection, handle, catalog, confirmed)
			inventory, bindings, key_check = unpack(self._local)
			tag = binding_tag(key, device_identity, selected)
			if key_check is not None and not compare_digest(key_check, hmac_new(key, b'KeyCore/Inventory/v1/key-check', sha256).hexdigest()):
				raise ValueError('binding key changed')
			ident = bindings.get(tag)
			if ident is None:
				return None
			item = next(i for i in decode(inventory)['items'] if i['id'] == ident)
			if item['presence'] != 'present' or (item['device'], item['rp_id'], item['service'], item['account']) != (device, selected.rp_id, selected.service, selected.account):
				raise ValueError('bound record changed; explicit review required')
			return item
		return self._access.run_local(Action.READ_LOCAL, read)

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

	def rebind(self, connection, device_identity, handle, catalog, key, device, observed_at, confirmed, record):
		def edit():
			pending, self._pending = self._pending, None
			if pending != (self._access.device_epoch(), device_identity, self._revision):
				self._selection.invalidate()
				raise ValueError('stale capture selection')
			selected = self._selection.consume_inventory(connection, handle, catalog, confirmed)
			candidate, ident = plan_rebind(self._local, self._local, record, key, device_identity, selected, catalog, device, observed_at, confirmed)
			self._local = self._check(candidate)
			self._revision += 1
			return ident
		return self._access.run_local(Action.EDIT_METADATA, edit)

	def prepare_import(self, expected, inventory):
		# 完全性検証済みの台帳を信頼済み復旧サービスから受け取る。候補の平文は保持しない。
		def prepare():
			self._import_pending = None
			epoch = self._access.device_epoch()
			if not isinstance(expected, bytes) or unpack(self._local)[0] != expected:
				raise ValueError('stale import selection')
			candidate = self._check(plan_local_import(self._local, self._local, inventory, True))
			target = token_hex(32)
			self._import_pending = (target, epoch, self._revision, sha256(candidate).digest())
			return target
		return self._access.run_local(Action.READ_LOCAL, prepare)

	def apply_import(self, target, inventory, confirmed):
		# 再認証の対象とプレビュー時の候補・現在の世代を照合してからRAMだけを置換する。
		def apply():
			pending, self._import_pending = self._import_pending, None
			if pending is None or pending[:3] != (target, self._access.device_epoch(), self._revision):
				raise ValueError('stale import selection')
			candidate = self._check(plan_local_import(self._local, self._local, inventory, confirmed))
			if not compare_digest(pending[3], sha256(candidate).digest()):
				raise ValueError('import candidate changed')
			self._local = candidate
			self._revision += 1
			self.clear_selection()
		return self._access.run_local_critical(Action.IMPORT_BACKUP, target, apply)

	def prepare_export(self, expected):
		# 台帳のエクスポート対象は選択時のRAM世代に固定する。
		def prepare():
			self._export_pending = None
			epoch = self._access.device_epoch()
			if not isinstance(expected, bytes) or unpack(self._local)[0] != expected:
				raise ValueError('stale export selection')
			target = token_hex(32)
			self._export_pending = (target, epoch, self._revision)
			return target
		return self._access.run_local(Action.READ_LOCAL, prepare)

	def export_inventory(self, target, confirmed):
		# 信頼済み暗号化サービス専用。照合表やkey_checkを含めず、平文ファイルは作らない。
		def export():
			pending, self._export_pending = self._export_pending, None
			if confirmed is not True or pending is None or pending != (target, self._access.device_epoch(), self._revision):
				raise ValueError('stale or unconfirmed export')
			return unpack(self._local)[0]
		return self._access.run_local_critical(Action.EXPORT_BACKUP, target, export)
