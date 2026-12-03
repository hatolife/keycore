from pathlib import Path
import sys
import threading
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import TIMES, decode, encode, plan_replacement
from manager_access import ManagerAccess
from manager_inventory import ManagerInventory
from passkey_metadata import plan_metadata, records


def record(ident, device='local-1', kind='fido2-discoverable'):
	return dict(id=ident*32, kind=kind, device=device, service='example.invalid', rp_id='example.invalid', account='same', comment='', source='user', presence='unknown', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES))


class AtomicMetadataTest(unittest.TestCase):
	def setUp(self):
		self.doc = dict(version=1, items=[record('1'), record('2', 'local-2'), record('3', kind='totp')])
		self.raw = encode(self.doc)
		self.access = ManagerAccess(lambda *_: True)
		self.inventory = ManagerInventory(self.access, self.raw)

	def test_migration_and_identity(self):
		selected = records(self.raw)[0]
		unchanged = decode(plan_metadata(self.raw, selected, 'note', ''))
		self.assertEqual(unchanged['version'], 1)
		self.access.unlock()
		self.inventory.edit_metadata(selected, '試験 <tag>', '仕事用')
		doc = decode(self.inventory.snapshot())
		expected = decode(self.raw)
		expected['version'] = 2
		for item in expected['items']:
			item['display_label'] = ''
		expected['items'][0].update(comment='試験 <tag>', display_label='仕事用')
		self.assertEqual(doc, expected)
		self.assertEqual(selected, self.doc['items'][0])
		self.inventory.edit_metadata(self.inventory.passkeys()[0], '', '')
		self.assertEqual(decode(self.inventory.snapshot())['version'], 2)
		self.assertEqual(self.inventory.passkeys()[0]['display_label'], '')

	def test_failure_is_atomic(self):
		self.access.unlock()
		selected = self.inventory.passkeys()[0]
		for comment, label in (('valid', 'x'*129), ('x'*513, 'valid'), ('valid', None), ('bad\x00', 'valid')):
			with self.assertRaises(ValueError):
				self.inventory.edit_metadata(selected, comment, label)
			self.assertEqual(self.inventory.snapshot(), self.raw)
		with self.assertRaises(ValueError):
			self.inventory.edit_metadata(self.doc['items'][2], 'note', 'label')
		self.assertEqual(self.inventory.snapshot(), self.raw)
		self.inventory.edit_comment(selected, 'other edit')
		before = self.inventory.snapshot()
		with self.assertRaises(ValueError):
			self.inventory.edit_metadata(selected, 'stale', 'stale')
		self.assertEqual(self.inventory.snapshot(), before)

	def test_permissions(self):
		selected = records(self.raw)[0]
		with self.assertRaises(PermissionError):
			self.inventory.edit_metadata(selected, 'note', 'label')
		self.access.unlock()
		self.access.connection_changed(True)
		with self.assertRaises(PermissionError):
			self.inventory.edit_metadata(selected, 'note', 'label')
		self.access.unlock()
		self.assertEqual(self.inventory.snapshot(), self.raw)

	def test_preserve_v3_replacement(self):
		linked = plan_replacement(self.raw, self.raw, '1'*32, '2'*32)
		before = decode(linked)
		updated = decode(plan_metadata(linked, records(linked)[0], 'old', 'history'))
		before['items'][0].update(comment='old', display_label='history')
		self.assertEqual(updated, before)

	def test_concurrent_edit(self):
		self.access.unlock()
		selected = self.inventory.passkeys()[0]
		barrier = threading.Barrier(3)
		outcomes = []
		def edit(value):
			barrier.wait(2)
			try:
				self.inventory.edit_metadata(selected, value, value)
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
		item = self.inventory.passkeys()[0]
		self.assertEqual(item['comment'], item['display_label'])
		self.assertIn(item['comment'], outcomes)


if __name__ == '__main__':
	unittest.main()
