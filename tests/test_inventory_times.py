from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import TIMES, decode, encode
from manager_access import ManagerAccess
from manager_inventory import ManagerInventory


class InventoryTimesTest(unittest.TestCase):
	def setUp(self):
		self.now = 100
		self.access = ManagerAccess(lambda *_: True, lambda: self.now)
		self.item = dict(id='1'*32, kind='u2f', device='local-1', service='example.invalid', rp_id='example.invalid', account='test', comment='', source='user', presence='unknown', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES))
		self.raw = encode(dict(version=1, items=[self.item]))
		self.manager = ManagerInventory(self.access, self.raw)

	def test_report_and_clear(self):
		self.access.unlock()
		self.manager.edit_reported_time(self.item, 'created_at', '2026-12-01', 'day', True)
		selected = self.manager.passkeys()[0]
		self.assertEqual(selected['times']['created_at'], dict(value='2026-12-01', precision='day', source='user', confidence='estimated'))
		self.assertIsNone(selected['times']['registered_at'])
		self.manager.edit_reported_time(selected, 'created_at', None)
		self.assertEqual(self.manager.snapshot(), self.raw)

	def test_invalid_and_stale(self):
		self.access.unlock()
		for args in (('last_verified_at', '2026-12-01', 'day'), ('created_at', '2026-02-30', 'day'), ('created_at', None, 'day'), ('created_at', '2026-12-01', 'second'), ('created_at', '2026-12-01', 'day', 1)):
			with self.assertRaises(ValueError):
				self.manager.edit_reported_time(self.item, *args)
		self.assertEqual(self.manager.snapshot(), self.raw)
		self.manager.edit_comment(self.item, 'updated')
		with self.assertRaises(ValueError):
			self.manager.edit_reported_time(self.item, 'registered_at', '2026-12-01', 'day')

	def test_observed_time_preserved(self):
		self.access.unlock()
		self.item['times']['registered_at'] = dict(value='2026-12-01', precision='day', source='device', confidence='verified')
		manager = ManagerInventory(self.access, encode(dict(version=1, items=[self.item])))
		for value, precision in ((None, None), ('2026-12-02', 'day')):
			with self.assertRaises(ValueError):
				manager.edit_reported_time(self.item, 'registered_at', value, precision)
		self.assertEqual(manager.passkeys(), [self.item])

	def test_auth_and_v3(self):
		with self.assertRaises(PermissionError):
			self.manager.edit_reported_time(self.item, 'registered_at', '2026-12-01', 'day')
		self.access.unlock()
		self.item['display_label'] = 'label'
		manager = ManagerInventory(self.access, encode(dict(version=3, items=[self.item], replacements={})))
		manager.edit_reported_time(self.item, 'registered_at', '2026-12-01T12:34:56Z', 'second')
		doc = decode(manager.snapshot())
		self.assertEqual(doc['version'], 3)
		self.assertEqual(doc['replacements'], {})
		self.assertEqual(doc['items'][0]['times']['registered_at']['confidence'], 'reported')
		self.now += 300
		with self.assertRaises(PermissionError):
			manager.edit_reported_time(doc['items'][0], 'registered_at', None)


if __name__ == '__main__':
	unittest.main()
