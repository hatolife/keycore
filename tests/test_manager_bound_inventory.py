from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import Catalog, Credential
from credential_inventory import decode, encode
from inventory_bindings import pack, unpack
from manager_access import ManagerAccess
from manager_bound_inventory import ManagerBoundInventory


class ManagerBoundInventoryTest(unittest.TestCase):
	def setUp(self):
		self.access = ManagerAccess(lambda *_: True)
		self.raw = encode(dict(version=1, items=[]))
		self.local = pack(self.raw, {})
		self.manager = ManagerBoundInventory(self.access, self.local, 4096)
		self.connection = object()
		self.identity = b'd'*32
		self.catalog = Catalog(1, 1, (Credential('example.invalid','Example','same','',b'user',b'credential'),))
		self.handle = None

	def begin(self):
		self.handle = self.manager.begin_capture(self.connection, self.identity, self.catalog)[0]['handle']

	def unlock(self):
		self.access.connection_changed(True)
		self.access.unlock()
		self.begin()

	def capture(self, **changes):
		args = dict(connection=self.connection, device_identity=self.identity, handle=self.handle, catalog=self.catalog, key=b'k'*32, device='local-1', observed_at='2026-12-03T00:00:00Z', confirmed=True)
		args.update(changes)
		return self.manager.capture(**args)

	def test_reopen_and_edit(self):
		self.unlock()
		ident = self.capture()
		item = decode(self.manager.snapshot())['items'][0]
		self.manager.edit_metadata(item, 'note', 'label')
		local = self.manager.storage_candidate()
		self.assertEqual(len(unpack(local)[1]), 1)
		self.assertNotIn(next(iter(unpack(local)[1])).encode(), self.manager.snapshot())
		self.manager = ManagerBoundInventory(self.access, local, 4096)
		self.begin()
		self.assertEqual(self.capture(), ident)
		item = decode(self.manager.snapshot())['items'][0]
		self.assertEqual((item['comment'], item['display_label']), ('note','label'))

	def test_authorization_and_identity(self):
		with self.assertRaises(PermissionError):
			self.manager.snapshot()
		self.unlock()
		with self.assertRaises(ValueError):
			self.capture(device_identity=b'e'*32)
		self.begin()
		self.access.lock()
		self.access.unlock()
		with self.assertRaises(ValueError):
			self.capture()
		self.begin()
		self.manager.clear_selection()
		with self.assertRaises(ValueError):
			self.capture()
		self.assertEqual(self.manager.storage_candidate(), self.local)

	def test_capacity_is_atomic(self):
		self.manager = ManagerBoundInventory(self.access, self.local, len(self.local))
		self.unlock()
		with self.assertRaises(ValueError):
			self.capture()
		self.assertEqual(self.manager.storage_candidate(), self.local)

	def test_pin_observation_and_stale_capture(self):
		self.unlock()
		args = dict(kind='fido-pin', device='local-1', service='', account='', configured=True, observed_at='2026-12-03T00:00:00Z', confirmed=True)
		epoch = self.access.device_epoch()
		self.manager.observe_device_metadata(self.raw, epoch, **args)
		with self.assertRaises(ValueError):
			self.capture()
		self.assertTrue(decode(self.manager.snapshot())['items'][0]['pin_configured'])
		self.access.lock()
		self.access.unlock()
		with self.assertRaises(ValueError):
			self.manager.observe_device_metadata(self.manager.snapshot(), epoch, **args)


if __name__ == '__main__':
	unittest.main()
