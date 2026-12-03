from dataclasses import replace
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import Catalog, Credential
from credential_inventory import decode, encode
from inventory_bindings import pack, unpack
from manager_access import ManagerAccess
from manager_bound_inventory import ManagerBoundInventory


class BoundMetadataTest(unittest.TestCase):
	def setUp(self):
		self.access = ManagerAccess(lambda *_: True)
		self.raw = encode(dict(version=1, items=[]))
		self.local = pack(self.raw, {})
		self.manager = ManagerBoundInventory(self.access, self.local, 4096)
		self.identity = b'd'*32
		self.credential = Credential('example.invalid', 'Example', 'same', 'Display', b'user', b'credential')
		self.reconnect()

	def reconnect(self):
		self.access.connection_changed(True)
		self.access.unlock()
		self.connection = object()
		self.catalog = Catalog(1, 1, (self.credential,))
		self.begin()

	def begin(self):
		self.handle = self.manager.begin_capture(self.connection, self.identity, self.catalog)[0]['handle']

	def args(self):
		return dict(connection=self.connection, device_identity=self.identity, handle=self.handle, catalog=self.catalog, key=b'k'*32, device='local-1', confirmed=True)

	def capture(self, **changes):
		args = dict(self.args(), observed_at='2026-12-03T00:00:00Z')
		args.update(changes)
		return self.manager.capture(**args)

	def resolve(self, **changes):
		args = self.args()
		args.update(changes)
		return self.manager.resolve(**args)

	def test_capture_reload_and_edit(self):
		ident = self.capture(comment='note', display_label='label')
		local = self.manager.storage_candidate()
		self.manager = ManagerBoundInventory(self.access, local, 4096)
		self.reconnect()
		item = self.resolve()
		self.assertEqual((item['id'], item['comment'], item['display_label']), (ident, 'note', 'label'))
		self.assertEqual(self.manager.storage_candidate(), local)
		self.manager.edit_metadata(item, 'edited', 'new')
		self.begin()
		self.assertEqual(self.resolve()['comment'], 'edited')
		self.assertEqual(unpack(self.manager.storage_candidate())[1], unpack(local)[1])

	def test_capture_existing_and_invalid_are_atomic(self):
		ident = self.capture(comment='note', display_label='label')
		before = self.manager.storage_candidate()
		for changes in (dict(comment='only'), dict(display_label='only'), dict(comment='ok', display_label='x'*129), dict(comment='bad\x00', display_label='ok')):
			self.begin()
			with self.assertRaises(ValueError):
				self.capture(observed_at='2026-12-04T00:00:00Z', **changes)
			self.assertEqual(self.manager.storage_candidate(), before)
		self.begin()
		self.assertEqual(self.capture(), ident)
		self.assertEqual(self.manager.storage_candidate(), before)
		self.begin()
		self.assertEqual(self.capture(comment='', display_label=''), ident)
		self.assertEqual(decode(self.manager.snapshot())['items'][0]['display_label'], '')

	def test_wrong_device_and_same_account(self):
		first = self.capture(comment='first', display_label='one')
		self.identity = b'e'*32
		self.reconnect()
		self.assertIsNone(self.resolve())
		self.begin()
		second = self.capture(comment='second', display_label='two')
		self.assertNotEqual(first, second)
		self.begin()
		self.assertEqual(self.resolve()['id'], second)
		self.identity = b'd'*32
		self.reconnect()
		self.assertEqual(self.resolve()['id'], first)

	def test_selection_and_auth_revocation(self):
		self.capture()
		self.begin()
		with self.assertRaises(ValueError):
			self.resolve(catalog=Catalog(1, 1, (replace(self.credential, credential_id=b'other'),)))
		with self.assertRaises(ValueError):
			self.resolve()
		self.begin()
		with self.assertRaises(ValueError):
			self.resolve(device_identity=b'e'*32)
		self.begin()
		with self.assertRaises(ValueError):
			self.resolve(key=b'x'*32)
		self.begin()
		self.access.lock()
		with self.assertRaises(PermissionError):
			self.resolve()
		self.access.unlock()
		with self.assertRaises(ValueError):
			self.resolve()

	def test_stale_inventory_and_capacity(self):
		self.capture()
		self.begin()
		item = decode(self.manager.snapshot())['items'][0]
		self.manager.edit_metadata(item, 'changed', '')
		before = self.manager.storage_candidate()
		with self.assertRaises(ValueError):
			self.resolve()
		self.manager = ManagerBoundInventory(self.access, before, len(before))
		self.begin()
		with self.assertRaises(ValueError):
			self.capture(comment='x'*512, display_label='y'*128)
		self.assertEqual(self.manager.storage_candidate(), before)

	def test_removed_or_changed_record(self):
		self.capture()
		inventory, bindings, key_check = unpack(self.manager.storage_candidate())
		doc = decode(inventory)
		doc['items'][0]['presence'] = 'removed'
		self.manager = ManagerBoundInventory(self.access, pack(encode(doc), bindings, key_check), 4096)
		self.begin()
		with self.assertRaises(ValueError):
			self.resolve()
		self.begin()
		with self.assertRaises(ValueError):
			self.capture(comment='new', display_label='new')
		self.assertEqual(decode(self.manager.snapshot())['items'][0]['presence'], 'removed')


if __name__ == '__main__':
	unittest.main()
