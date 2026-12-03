from dataclasses import replace
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import Catalog, Credential
from credential_inventory import encode
from manager_access import ManagerAccess
from manager_inventory import ManagerInventory
from passkey_binding import EMPTY_BINDINGS


class ManagerBindingTest(unittest.TestCase):
	def setUp(self):
		self.access = ManagerAccess(lambda *_: True)
		self.raw = encode(dict(version=1, items=[]))
		self.manager = ManagerInventory(self.access, self.raw, bindings=EMPTY_BINDINGS)
		self.key = bytes(range(32))
		self.device = b'fake-device-id-1'
		self.credential = Credential('example.invalid', 'Example', 'same', 'Display', b'user', b'credential')
		self.reconnect()

	def reconnect(self):
		self.access.connection_changed(True)
		self.access.unlock()
		self.connection = object()
		self.catalog = Catalog(1, 3, (self.credential,))
		self.select()

	def select(self):
		self.handle = self.manager.begin_passkey_capture(self.connection, self.catalog)[0]['handle']

	def capture(self, **overrides):
		args = dict(expected=self.manager.snapshot(), connection=self.connection, handle=self.handle, fresh_catalog=self.catalog, device='local-1', observed_at='2026-12-03T00:00:00Z', confirmed=True, binding_key=self.key, device_identity=self.device, comment='note', display_label='label')
		args.update(overrides)
		return self.manager.capture_passkey(**args)

	def resolve(self, **overrides):
		args = dict(connection=self.connection, handle=self.handle, fresh_catalog=self.catalog, confirmed=True, binding_key=self.key, device_identity=self.device)
		args.update(overrides)
		return self.manager.resolve_bound_passkey(**args)

	def test_reload_and_edit(self):
		ident = self.capture()
		state = self.manager.bound_snapshot()
		self.manager = ManagerInventory(self.access, state[0], bindings=state[1])
		self.reconnect()
		item = self.resolve()
		self.assertEqual((item['id'], item['comment'], item['display_label']), (ident, 'note', 'label'))
		self.manager.edit_metadata(item, 'edited', 'new')
		self.select()
		self.assertEqual(self.resolve()['comment'], 'edited')
		self.assertEqual(self.manager.bound_snapshot()[1], state[1])

	def test_duplicate_and_invalid_capture_are_atomic(self):
		self.capture()
		before = self.manager.bound_snapshot()
		for changes in (dict(), dict(binding_key=b'x'*32), dict(binding_key=None), dict(device_identity=None), dict(display_label='x'*129)):
			self.select()
			with self.assertRaises(ValueError):
				self.capture(**changes)
			self.assertEqual(self.manager.bound_snapshot(), before)

	def test_wrong_device_and_same_account(self):
		first = self.capture()
		self.reconnect()
		self.assertIsNone(self.resolve(device_identity=b'fake-device-id-2'))
		self.select()
		second = self.capture(device_identity=b'fake-device-id-2')
		self.assertNotEqual(first, second)
		self.select()
		self.assertEqual(self.resolve(device_identity=b'fake-device-id-2')['id'], second)
		self.select()
		self.assertEqual(self.resolve()['id'], first)

	def test_selection_and_auth_revocation(self):
		self.capture()
		self.select()
		with self.assertRaises(ValueError):
			self.resolve(fresh_catalog=Catalog(1, 3, (replace(self.credential, credential_id=b'other'),)))
		with self.assertRaises(ValueError):
			self.resolve()
		self.select()
		self.access.lock()
		with self.assertRaises(PermissionError):
			self.resolve()
		with self.assertRaises(PermissionError):
			self.manager.bound_snapshot()
		self.access.unlock()
		with self.assertRaises(ValueError):
			self.resolve()

	def test_legacy_store_requires_explicit_configuration(self):
		self.manager = ManagerInventory(self.access, self.raw)
		self.select()
		with self.assertRaises(ValueError):
			self.capture()
		self.assertEqual(self.manager.snapshot(), self.raw)
		self.select()
		self.capture(binding_key=None, device_identity=None)
		with self.assertRaises(ValueError):
			self.manager.bound_snapshot()
		self.select()
		with self.assertRaises(ValueError):
			self.resolve()


if __name__ == '__main__':
	unittest.main()
