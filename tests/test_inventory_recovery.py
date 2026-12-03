from pathlib import Path
import sys
import threading
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import TIMES, decode, encode, plan_recovery, recovery_records
from manager_access import ManagerAccess
from manager_inventory import ManagerInventory


def record(ident, device='local-1'):
	return dict(id=ident*32, kind='fido2-discoverable', device=device, service='example.invalid', rp_id='example.invalid', account='test', comment='試験', source='user', presence='unknown', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES))


class InventoryRecoveryTest(unittest.TestCase):
	def setUp(self):
		self.doc = dict(version=1, items=[record('0'), record('1', 'local-2')])
		self.original = encode(self.doc)
		self.now = 100
		self.access = ManagerAccess(lambda *_: True, lambda: self.now)
		self.manager = ManagerInventory(self.access, self.original)

	def test_edit_only_recovery(self):
		selected = self.doc['items'][0]
		changed = plan_recovery(self.original, selected, 'registered')
		expected = decode(self.original)
		expected['items'][0]['recovery'] = 'registered'
		self.assertEqual(decode(changed), expected)
		self.assertEqual(selected['recovery'], 'pending')
		with self.assertRaises(ValueError):
			plan_recovery(changed, selected, 'deferred')
		for state in ('', 'present', None):
			with self.assertRaises(ValueError):
				plan_recovery(changed, expected['items'][0], state)
		with self.assertRaises(ValueError):
			plan_recovery(changed, record('2'), 'deferred')

	def test_order_and_precision(self):
		self.doc['items'].extend(record(i) for i in ('2', '3', '4', '5'))
		for index, value, precision in ((1,'2026-12-01','day'), (2,'2026-12-01T23:00:00Z','second'), (3,'2026-12-01T01:00:00Z','second'), (4,'2026-12-02','day'), (5,'2026-11-30','day')):
			self.doc['items'][index]['times']['registered_at'] = dict(value=value, precision=precision, source='user', confidence='reported')
		data = encode(self.doc)
		for newest, order in ((True,'423150'), (False,'532140')):
			items = recovery_records(data, newest_first=newest)
			self.assertEqual(''.join(i['id'][0] for i in items), order)
			self.assertEqual({i['id']:i for i in items}, {i['id']:i for i in self.doc['items']})
		self.assertEqual(recovery_records(data, 'created_at'), self.doc['items'])
		for key, direction in (('invalid', True), ('created_at', 1)):
			with self.assertRaises(ValueError):
				recovery_records(data, key, direction)

	def test_auth_and_reopen(self):
		selected = self.doc['items'][0]
		for operation in (self.manager.recovery_records, lambda: self.manager.edit_recovery(selected, 'registered')):
			with self.assertRaises(PermissionError):
				operation()
		self.access.unlock()
		self.manager.edit_recovery(selected, 'not-required')
		selected = self.manager.recovery_records()[0]
		self.assertEqual(selected['recovery'], 'not-required')
		self.manager.edit_recovery(selected, 'pending')
		self.assertEqual(self.manager.snapshot(), self.original)
		self.now += 300
		with self.assertRaises(PermissionError):
			self.manager.edit_recovery(self.doc['items'][0], 'deferred')

	def test_concurrent_edit(self):
		self.access.unlock()
		selected = self.manager.recovery_records()[0]
		barrier = threading.Barrier(3)
		outcomes = []
		def edit(state):
			barrier.wait(2)
			try:
				self.manager.edit_recovery(selected, state)
				outcomes.append(state)
			except ValueError:
				outcomes.append(None)
		workers = [threading.Thread(target=edit, args=(state,)) for state in ('registered', 'deferred')]
		for worker in workers:
			worker.start()
		barrier.wait(2)
		for worker in workers:
			worker.join(3)
		self.assertEqual(len(outcomes), 2)
		self.assertEqual(outcomes.count(None), 1)
		self.assertIn(self.manager.recovery_records()[0]['recovery'], outcomes)

	def test_v2_and_removed_record(self):
		self.doc['version'] = 2
		for item in self.doc['items']:
			item['display_label'] = 'label'
		self.doc['items'][0]['presence'] = 'removed'
		data = encode(self.doc)
		selected = recovery_records(data)[0]
		changed = decode(plan_recovery(data, selected, 'old-registration-removed'))
		self.doc['items'][0]['recovery'] = 'old-registration-removed'
		self.assertEqual(changed, self.doc)


if __name__ == '__main__':
	unittest.main()
