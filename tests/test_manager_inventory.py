from pathlib import Path
import sys
import threading
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import encode, decode
from manager_access import Action, ManagerAccess
from manager_inventory import ManagerInventory
from test_credential_inventory import record


class ManagerInventoryTest(unittest.TestCase):
	def setUp(self):
		self.now = 100
		self.original = encode(dict(version=1, items=[record()]))
		self.access = ManagerAccess(lambda *_: True, lambda: self.now)
		self.inventory = ManagerInventory(self.access, self.original)

	def test_unauthenticated(self):
		selected = decode(self.original)['items'][0]
		for operation in (self.inventory.snapshot, self.inventory.passkeys, lambda: self.inventory.edit_comment(selected, 'note'), lambda: self.inventory.edit_label(selected, 'label')):
			with self.assertRaises(PermissionError):
				operation()
		self.access.unlock()
		self.assertEqual(self.inventory.snapshot(), self.original)

	def test_read_edit_and_revocation(self):
		self.access.unlock()
		selected = self.inventory.passkeys()[0]
		self.inventory.edit_comment(selected, 'note')
		with self.assertRaises(ValueError):
			self.inventory.edit_label(selected, 'stale')
		self.inventory.edit_label(self.inventory.passkeys()[0], 'label')
		self.assertEqual(self.inventory.passkeys()[0]['comment'], 'note')
		self.assertEqual(self.inventory.passkeys()[0]['display_label'], 'label')
		self.assertEqual(decode(self.inventory.snapshot())['version'], 2)
		self.access.lock()
		with self.assertRaises(PermissionError):
			self.inventory.snapshot()
		self.access.unlock()
		self.now += 300
		with self.assertRaises(PermissionError):
			self.inventory.passkeys()

	def test_read_copy_and_invalid_edit(self):
		self.access.unlock()
		selected = self.inventory.passkeys()[0]
		selected['account'] = 'other'
		self.assertNotEqual(self.inventory.passkeys()[0]['account'], 'other')
		with self.assertRaises(ValueError):
			self.inventory.edit_comment(selected, 'note')
		with self.assertRaises(ValueError):
			self.inventory.edit_label(self.inventory.passkeys()[0], 'x'*129)
		self.assertEqual(self.inventory.snapshot(), self.original)

	def test_concurrent_edits(self):
		self.access.unlock()
		selected = self.inventory.passkeys()[0]
		barrier = threading.Barrier(3)
		outcomes = []
		def edit(value):
			barrier.wait(2)
			try:
				self.inventory.edit_comment(selected, value)
				outcomes.append(value)
			except ValueError:
				outcomes.append(None)
		workers = [threading.Thread(target=edit, args=(value,)) for value in ('first', 'second')]
		for worker in workers:
			worker.start()
		barrier.wait(2)
		for worker in workers:
			worker.join(3)
		self.assertEqual(len(outcomes), 2)
		self.assertEqual(outcomes.count(None), 1)
		self.assertIn(self.inventory.passkeys()[0]['comment'], outcomes)

	def test_local_scope(self):
		self.access.unlock()
		for action in (Action.READ_DEVICE, Action.IMPORT_BACKUP, 'READ_LOCAL'):
			with self.assertRaises(PermissionError):
				self.access.run_local(action, lambda: self.fail('unexpected call'))


if __name__ == '__main__':
	unittest.main()
