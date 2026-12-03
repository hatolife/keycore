from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import Catalog, Credential
from credential_inventory import decode, encode
from manager_access import ManagerAccess
from manager_inventory import ManagerInventory


class InventoryCaptureTest(unittest.TestCase):
	def setUp(self):
		self.access = ManagerAccess(lambda *_: True)
		self.raw = encode(dict(version=1, items=[]))
		self.manager = ManagerInventory(self.access, self.raw)
		self.connection = object()
		self.credential = Credential('example.invalid', 'Example', 'same', 'Display', b'private-user-handle', b'private-credential-id')
		self.catalog = Catalog(1, 3, (self.credential,))
		self.handle = None

	def capture(self, **overrides):
		args = dict(expected=self.raw, connection=self.connection, handle=self.handle, fresh_catalog=self.catalog, device='local-1', observed_at='2026-12-03T00:00:00Z', confirmed=True)
		args.update(overrides)
		return self.manager.capture_passkey(**args)

	def unlock(self):
		self.access.connection_changed(True)
		self.access.unlock()
		self.handle = self.manager.begin_passkey_capture(self.connection, self.catalog)[0]['handle']

	def test_capture_no_raw_identifiers(self):
		self.unlock()
		ident = self.capture()
		data = self.manager.snapshot()
		self.assertNotIn(b'private-', data)
		item = decode(data)['items'][0]
		self.assertEqual(item['id'], ident)
		self.assertEqual((item['source'], item['presence']), ('device', 'present'))
		self.assertIsNone(item['times']['created_at'])
		self.assertIsNone(item['times']['registered_at'])
		self.assertEqual(item['times']['last_verified_at']['confidence'], 'estimated')
		with self.assertRaises(ValueError):
			self.capture(expected=data)
		self.assertEqual(self.manager.snapshot(), data)

	def test_auth_and_connection(self):
		with self.assertRaises(PermissionError):
			self.capture()
		self.access.unlock()
		with self.assertRaises(PermissionError):
			self.manager.begin_passkey_capture(self.connection, self.catalog)
		self.unlock()
		with self.assertRaises(ValueError):
			self.capture(connection=object())
		self.assertEqual(self.manager.snapshot(), self.raw)

	def test_reauthentication_revokes_selection(self):
		self.unlock()
		self.access.lock()
		self.access.unlock()
		with self.assertRaises(ValueError):
			self.capture()
		self.assertEqual(self.manager.snapshot(), self.raw)

	def test_changed_or_unconfirmed(self):
		self.unlock()
		other = Credential('example.invalid', 'Example', 'same', 'Display', b'private-user-handle', b'other-id')
		for changes in (dict(fresh_catalog=Catalog(1, 3, (other,))), dict(confirmed=False), dict(observed_at='not-a-time')):
			self.handle = self.manager.begin_passkey_capture(self.connection, self.catalog)[0]['handle']
			with self.assertRaises(ValueError):
				self.capture(**changes)
			self.assertEqual(self.manager.snapshot(), self.raw)

	def test_same_name_never_merges(self):
		self.unlock()
		first = self.capture()
		before = self.manager.snapshot()
		other = Credential('example.invalid', 'Example', 'same', 'Display', b'another-user', b'another-id')
		catalog = Catalog(2, 2, (self.credential, other))
		self.handle = self.manager.begin_passkey_capture(self.connection, catalog)[1]['handle']
		second = self.capture(expected=before, fresh_catalog=catalog)
		self.assertNotEqual(first, second)
		items = decode(self.manager.snapshot())['items']
		self.assertEqual(items[0], decode(before)['items'][0])
		self.assertEqual(len(items), 2)


if __name__ == '__main__':
	unittest.main()
