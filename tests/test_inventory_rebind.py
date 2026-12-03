from pathlib import Path
import os
import shutil
import tempfile
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import Catalog, Credential
from credential_inventory import decode, encode
from inventory_bindings import pack, unpack
from manager_access import Action, ManagerAccess
from manager_bound_inventory import ManagerBoundInventory


class InventoryRebindTest(unittest.TestCase):
	def setUp(self):
		self.access = ManagerAccess(lambda *_: True)
		self.access.connection_changed(True)
		self.access.unlock()
		self.empty = encode(dict(version=1, items=[]))
		self.manager = ManagerBoundInventory(self.access, pack(self.empty, {}), 4096)
		self.connection, self.identity, self.key = object(), b'd'*32, b'k'*32
		self.catalog = Catalog(1, 1, (Credential('example.invalid','Example','same','',b'user',b'credential'),))
		self.ident = self.manager.capture(**self.selection())
		self.manager.edit_metadata(decode(self.manager.snapshot())['items'][0], 'memo', 'label')
		self.original = self.manager.snapshot()

	def selection(self):
		handle = self.manager.begin_capture(self.connection, self.identity, self.catalog)[0]['handle']
		return dict(connection=self.connection, device_identity=self.identity, handle=handle, catalog=self.catalog, key=self.key, device='local-1', observed_at='2026-12-03T00:00:00Z', confirmed=True)

	def authorize(self, inventory):
		target = self.manager.prepare_import(self.manager.snapshot(), inventory)
		self.access.reauthenticate(Action.IMPORT_BACKUP, target)
		return target

	def restore(self, inventory):
		self.manager.apply_import(self.authorize(inventory), inventory, True)

	def test_rebind_after_restore(self):
		self.restore(self.original)
		self.assertEqual(unpack(self.manager.storage_candidate())[1], {})
		record = decode(self.original)['items'][0]
		self.key = b'z'*32
		self.assertEqual(self.manager.rebind(record=record, **self.selection()), self.ident)
		self.assertEqual(self.manager.snapshot(), self.original)
		self.assertEqual(self.manager.capture(**self.selection()), self.ident)
		with self.assertRaises(ValueError):
			self.manager.rebind(record=record, **self.selection())

	def test_rebind_rejects_wrong_record_and_device(self):
		self.restore(self.original)
		record = decode(self.original)['items'][0]
		before = self.manager.storage_candidate()
		for changes in (dict(record=dict(record, comment='other')), dict(device='different'), dict(confirmed=False), dict(observed_at='2026-12-02T00:00:00Z'), dict(catalog=Catalog(0,1,()))):
			args = dict(self.selection(), record=record)
			args.update(changes)
			with self.assertRaises(ValueError):
				self.manager.rebind(**args)
			self.assertEqual(self.manager.storage_candidate(), before)

	def test_removed_record_cannot_rebind(self):
		doc = decode(self.original)
		doc['items'][0]['presence'] = 'removed'
		self.restore(encode(doc))
		with self.assertRaises(ValueError):
			self.manager.rebind(record=doc['items'][0], **self.selection())

	def test_import_requires_fresh_grant_and_exact_candidate(self):
		before = self.manager.storage_candidate()
		target = self.manager.prepare_import(self.original, self.empty)
		with self.assertRaises(PermissionError):
			self.manager.apply_import(target, self.empty, True)
		self.access.reauthenticate(Action.IMPORT_BACKUP, target)
		with self.assertRaises(ValueError):
			self.manager.apply_import(target, self.original, True)
		self.assertEqual(self.manager.storage_candidate(), before)
		self.access.reauthenticate(Action.IMPORT_BACKUP, target)
		with self.assertRaises(ValueError):
			self.manager.apply_import(target, self.empty, True)

	def test_import_revision_and_connection(self):
		target = self.authorize(self.empty)
		item = decode(self.original)['items'][0]
		self.manager.edit_metadata(item, 'changed', 'label')
		self.manager.edit_metadata(decode(self.manager.snapshot())['items'][0], 'memo', 'label')
		self.assertEqual(self.manager.snapshot(), self.original)
		with self.assertRaises(ValueError):
			self.manager.apply_import(target, self.empty, True)
		target = self.authorize(self.empty)
		self.access.connection_changed(True)
		self.access.unlock()
		self.access.reauthenticate(Action.IMPORT_BACKUP, target)
		with self.assertRaises(ValueError):
			self.manager.apply_import(target, self.empty, True)

	def test_import_capacity_and_confirmation(self):
		self.manager = ManagerBoundInventory(self.access, pack(self.empty, {}), 100)
		with self.assertRaises(ValueError):
			self.manager.prepare_import(self.empty, self.original)
		self.assertEqual(self.manager.snapshot(), self.empty)
		target = self.authorize(self.empty)
		with self.assertRaises(ValueError):
			self.manager.apply_import(target, self.empty, False)

	def test_export_authorization(self):
		target = self.manager.prepare_export(self.original)
		with self.assertRaises(PermissionError):
			self.manager.export_inventory(target, True)
		self.access.reauthenticate(Action.EXPORT_BACKUP, target)
		self.assertEqual(self.manager.export_inventory(target, True), self.original)
		self.access.reauthenticate(Action.EXPORT_BACKUP, target)
		with self.assertRaises(ValueError):
			self.manager.export_inventory(target, True)
		target = self.manager.prepare_export(self.original)
		self.access.reauthenticate(Action.EXPORT_BACKUP, target)
		self.manager.edit_metadata(decode(self.original)['items'][0], 'other', 'label')
		with self.assertRaises(ValueError):
			self.manager.export_inventory(target, True)

	@unittest.skipUnless(os.name == 'posix' and shutil.which('gpg'), 'requires POSIX GnuPG')
	def test_independent_recovery_from_encrypted_backup(self):
		from backup_passphrase import PassphraseBackup
		from selective_backup import export, decode as decode_backup
		target = self.manager.prepare_export(self.original)
		self.access.reauthenticate(Action.EXPORT_BACKUP, target)
		payload = export(['inventory'], inventory=decode(self.manager.export_inventory(target, True)))
		with tempfile.TemporaryDirectory() as home:
			backup = PassphraseBackup(home)
			cipher = backup.encrypt(payload, b'isolated-test-password')
		self.access.connection_changed(False)
		# 元のデバイスを失った状態で独立復号し、移行先では別の登録として扱う。
		with tempfile.TemporaryDirectory() as home:
			backup = PassphraseBackup(home)
			recovered = encode(decode_backup(backup.decrypt(cipher, b'isolated-test-password'))['inventory'])
		self.assertEqual(recovered, self.original)
		self.manager = ManagerBoundInventory(self.access, pack(self.empty, {}), 4096)
		self.access.connection_changed(True)
		self.access.unlock()
		self.restore(recovered)
		self.identity, self.key = b'e'*32, b'z'*32
		self.connection = object()
		self.catalog = Catalog(1, 1, (Credential('example.invalid','Example','same','',b'user',b'new-credential'),))
		args = self.selection()
		args['device'] = 'replacement'
		new_id = self.manager.capture(**args)
		self.assertNotEqual(new_id, self.ident)
		self.manager.edit_replacement(self.manager.snapshot(), self.ident, new_id)
		doc = decode(self.manager.snapshot())
		self.assertEqual(doc['replacements'], {self.ident:new_id})
		self.assertEqual(doc['items'][0]['comment'], 'memo')
		self.assertNotIn(b'new-credential', self.manager.snapshot())


if __name__ == '__main__':
	unittest.main()
