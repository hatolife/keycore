"""認証済みManager向けのRAM内台帳API。永続化と認証器操作は行わない。"""
from uuid import uuid4
from credential_inventory import TIMES, decode, encode, plan_recovery, plan_replacement, recovery_records
from credential_selection import CredentialSelection
from inventory_capture import plan_capture
from inventory_times import plan_reported_time
from manager_access import Action
from passkey_binding import plan_binding, resolve_binding, validate_bindings
from passkey_metadata import plan_comment, plan_label, plan_metadata, records


class ManagerInventory:
	def __init__(self, access, inventory, *, bindings=None):
		self._access = access
		self._inventory = encode(decode(inventory))
		if bindings is not None:
			validate_bindings(self._inventory, bindings)
		self._bindings = bindings
		self._capture = CredentialSelection()
		self._capture_epoch = None

	def snapshot(self):
		return self._access.run_local(Action.READ_LOCAL, lambda: self._inventory)

	def bound_snapshot(self):
		# 暗号化保存庫への内部引渡し専用。GUIや復旧用バックアップに公開しない。
		def read():
			if self._bindings is None:
				raise ValueError('binding store not configured')
			return self._inventory, self._bindings
		return self._access.run_local(Action.READ_LOCAL, read)

	def passkeys(self):
		return self._access.run_local(Action.READ_LOCAL, lambda: records(self._inventory))

	def edit_comment(self, expected, comment):
		def edit():
			# 現在の台帳との照合から置換まで同一の排他区間で行う。
			self._inventory = plan_comment(self._inventory, expected, comment)
		self._access.run_local(Action.EDIT_METADATA, edit)

	def edit_label(self, expected, display_label):
		def edit():
			self._inventory = plan_label(self._inventory, expected, display_label)
		self._access.run_local(Action.EDIT_METADATA, edit)

	def edit_metadata(self, expected, comment, display_label):
		def edit():
			# 両項目を同じ認証・排他区間で検証し、成功時のみ置換する。
			self._inventory = plan_metadata(self._inventory, expected, comment, display_label)
		self._access.run_local(Action.EDIT_METADATA, edit)

	def recovery_records(self, sort_by='registered_at', newest_first=True):
		return self._access.run_local(Action.READ_LOCAL, lambda: recovery_records(self._inventory, sort_by, newest_first))

	def edit_recovery(self, expected, recovery):
		def edit():
			self._inventory = plan_recovery(self._inventory, expected, recovery)
		self._access.run_local(Action.EDIT_METADATA, edit)

	def add_manual_passkey(self, kind, device, service, rp_id, account, comment=''):
		def edit():
			if kind not in ('fido2-nondiscoverable', 'u2f'):
				raise ValueError('invalid manual passkey kind')
			doc = decode(self._inventory)
			# 手動登録は存在確認や作成日時の証明ではない。
			item = dict(id=uuid4().hex, kind=kind, device=device, service=service, rp_id=rp_id, account=account, comment=comment, source='user', presence='unknown', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES))
			if doc['version'] >= 2:
				item['display_label'] = ''
			doc['items'].append(item)
			self._inventory = encode(doc)
			return item['id']
		return self._access.run_local(Action.EDIT_METADATA, edit)

	def correct_manual_passkey(self, expected, service, rp_id, account):
		def edit():
			doc = decode(self._inventory)
			if not isinstance(expected, dict):
				raise ValueError('invalid selected record')
			for item in doc['items']:
				if item['id'] != expected.get('id'):
					continue
				# 実機確認済みの記録や古い選択は訂正しない。
				if item != expected or item['kind'] not in ('fido2-nondiscoverable', 'u2f') or item['source'] != 'user' or item['presence'] != 'unknown' or item['times']['last_verified_at'] is not None:
					raise ValueError('selected record cannot be corrected')
				item.update(service=service, rp_id=rp_id, account=account)
				self._inventory = encode(doc)
				return
			raise ValueError('selected record not found')
		self._access.run_local(Action.EDIT_METADATA, edit)

	def edit_replacement(self, expected, old, new, remove=False):
		def edit():
			self._inventory = plan_replacement(self._inventory, expected, old, new, remove)
		self._access.run_local(Action.EDIT_METADATA, edit)

	def edit_reported_time(self, expected, field, value, precision=None, estimated=False):
		def edit():
			self._inventory = plan_reported_time(self._inventory, expected, field, value, precision, estimated)
		self._access.run_local(Action.EDIT_METADATA, edit)

	def begin_passkey_capture(self, connection, catalog):
		def begin():
			self._capture_epoch = None
			epoch = self._access.device_epoch()
			rows = self._capture.refresh(connection, catalog)
			self._capture_epoch = epoch
			return rows
		return self._access.run_local(Action.READ_LOCAL, begin)

	def capture_passkey(self, expected, connection, handle, fresh_catalog, device, observed_at, confirmed, *, comment='', display_label='', binding_key=None, device_identity=None):
		def edit():
			# 接続オブジェクトとカタログは信頼済み上位層が取得する。
			epoch, self._capture_epoch = self._capture_epoch, None
			if epoch is None or epoch != self._access.device_epoch():
				self._capture.invalidate()
				raise ValueError('stale capture authorization')
			selected = self._capture.consume_inventory(connection, handle, fresh_catalog, confirmed)
			# 台帳追加と付加情報編集の両方が成功するまで現在の台帳を変更しない。
			candidate, ident = plan_capture(self._inventory, expected, selected, fresh_catalog, device, observed_at, confirmed)
			item = next(item for item in decode(candidate)['items'] if item['id'] == ident)
			candidate = plan_metadata(candidate, item, comment, display_label)
			bindings = self._bindings
			if bindings is not None:
				bindings = plan_binding(candidate, bindings, ident, binding_key, device_identity, selected)
			elif binding_key is not None or device_identity is not None:
				raise ValueError('binding store not configured')
			self._inventory, self._bindings = candidate, bindings
			return ident
		return self._access.run_local(Action.EDIT_METADATA, edit)

	def resolve_bound_passkey(self, connection, handle, fresh_catalog, confirmed, *, binding_key, device_identity):
		def read():
			# 同一接続の再列挙と認証世代を確認してから、一度限りの照合を行う。
			epoch, self._capture_epoch = self._capture_epoch, None
			if epoch is None or epoch != self._access.device_epoch():
				self._capture.invalidate()
				raise ValueError('stale capture authorization')
			selected = self._capture.consume_inventory(connection, handle, fresh_catalog, confirmed)
			if self._bindings is None:
				raise ValueError('binding store not configured')
			return resolve_binding(self._inventory, self._bindings, binding_key, device_identity, selected)
		return self._access.run_local(Action.READ_LOCAL, read)
