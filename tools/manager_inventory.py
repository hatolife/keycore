"""認証済みManager向けのRAM内台帳API。永続化と認証器操作は行わない。"""
from credential_inventory import decode, encode, plan_recovery, recovery_records
from manager_access import Action
from passkey_metadata import plan_comment, plan_label, records


class ManagerInventory:
	def __init__(self, access, inventory):
		self._access = access
		self._inventory = encode(decode(inventory))

	def snapshot(self):
		return self._access.run_local(Action.READ_LOCAL, lambda: self._inventory)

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

	def recovery_records(self, sort_by='registered_at', newest_first=True):
		return self._access.run_local(Action.READ_LOCAL, lambda: recovery_records(self._inventory, sort_by, newest_first))

	def edit_recovery(self, expected, recovery):
		def edit():
			self._inventory = plan_recovery(self._inventory, expected, recovery)
		self._access.run_local(Action.EDIT_METADATA, edit)
