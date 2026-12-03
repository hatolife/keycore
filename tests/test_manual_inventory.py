from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import TIMES, decode, encode
from manager_access import ManagerAccess
from manager_inventory import ManagerInventory


class ManualInventoryTest(unittest.TestCase):
	def setUp(self):
		self.now = 100
		self.access = ManagerAccess(lambda *_: True, lambda: self.now)
		self.manager = ManagerInventory(self.access, encode(dict(version=1, items=[])))

	def add(self, kind='u2f'):
		return self.manager.add_manual_passkey(kind, 'local-1', 'example.invalid', 'example.invalid', 'test', '試験')

	def test_auth_and_expiry(self):
		with self.assertRaises(PermissionError):
			self.add()
		self.access.unlock()
		self.add()
		selected = self.manager.passkeys()[0]
		self.now += 300
		with self.assertRaises(PermissionError):
			self.manager.correct_manual_passkey(selected, 'other', '', '')
		self.access.unlock()
		self.assertEqual(self.manager.passkeys(), [selected])

	def test_same_account_and_unknown(self):
		self.access.unlock()
		first, second = self.add(), self.add('fido2-nondiscoverable')
		self.assertNotEqual(first, second)
		items = self.manager.passkeys()
		for item in items:
			self.assertEqual(item['source'], 'user')
			self.assertEqual(item['presence'], 'unknown')
			self.assertEqual(item['times'], dict.fromkeys(TIMES))
			self.assertEqual(item['recovery'], 'pending')
		self.manager.correct_manual_passkey(items[0], 'corrected', 'new.invalid', 'other')
		items[0].update(service='corrected', rp_id='new.invalid', account='other')
		self.assertEqual(self.manager.passkeys(), items)

	def test_invalid_and_stale(self):
		self.access.unlock()
		self.add()
		selected = self.manager.passkeys()[0]
		self.manager.edit_comment(selected, 'new')
		before = self.manager.snapshot()
		with self.assertRaises(ValueError):
			self.manager.correct_manual_passkey(selected, 'other', '', '')
		with self.assertRaises(ValueError):
			self.add('fido2-discoverable')
		with self.assertRaises(ValueError):
			self.manager.correct_manual_passkey(self.manager.passkeys()[0], 'x'*257, '', '')
		self.assertEqual(self.manager.snapshot(), before)

	def test_v2_and_verified(self):
		self.access.unlock()
		self.add()
		self.manager.edit_label(self.manager.passkeys()[0], 'label')
		self.add()
		doc = decode(self.manager.snapshot())
		self.assertEqual(doc['version'], 2)
		self.assertEqual([i['display_label'] for i in doc['items']], ['label', ''])
		for changes in (dict(source='device'), dict(presence='present'), dict(times=dict(dict.fromkeys(TIMES), last_verified_at=dict(value='2026-12-03', precision='day', source='device', confidence='verified')))):
			doc['items'][0].update(changes)
			manager = ManagerInventory(self.access, encode(doc))
			before = manager.snapshot()
			with self.assertRaises(ValueError):
				manager.correct_manual_passkey(manager.passkeys()[0], 'other', '', '')
			self.assertEqual(manager.snapshot(), before)
			doc['items'][0].update(source='user', presence='unknown', times=dict.fromkeys(TIMES))


if __name__ == '__main__':
	unittest.main()
