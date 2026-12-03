from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import TIMES, decode, encode, plan_replacement
from manager_access import ManagerAccess
from manager_inventory import ManagerInventory


def record(ident, **changes):
	item = dict(id=ident*32, kind='u2f', device='local-'+ident, service='example.invalid', rp_id='example.invalid', account='test', comment='', source='user', presence='unknown', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES))
	item.update(changes)
	return item


class ReplacementTest(unittest.TestCase):
	def setUp(self):
		self.ids = [i*32 for i in '12345']
		self.raw = encode(dict(version=1, items=[record('1'), record('2'), record('3'), record('4', account='other'), record('5', kind='totp')]))
		self.access = ManagerAccess(lambda *_: True)
		self.manager = ManagerInventory(self.access, self.raw)

	def test_link_unlink_and_preserve(self):
		a, b, c, _, _ = self.ids
		linked = plan_replacement(self.raw, self.raw, a, b)
		doc = decode(linked)
		expected = decode(self.raw)
		for item in expected['items']:
			item['display_label'] = ''
		self.assertEqual(doc, dict(version=3, items=expected['items'], replacements={a:b}))
		linked = plan_replacement(linked, linked, b, c)
		self.assertEqual(decode(linked)['replacements'], {a:b, b:c})
		self.assertEqual(decode(plan_replacement(linked, linked, a, b, True))['replacements'], {b:c})
		self.assertEqual(decode(self.raw)['version'], 1)

	def test_invalid_graph(self):
		a, b, c, d, e = self.ids
		linked = plan_replacement(self.raw, self.raw, a, b)
		for old, new in ((a,c), (b,a), (c,b), (c,c), (c,d), (c,e), (c,'0'*32)):
			with self.assertRaises(ValueError):
				plan_replacement(linked, linked, old, new)
		with self.assertRaises(ValueError):
			plan_replacement(linked, self.raw, b, c)
		with self.assertRaises(ValueError):
			plan_replacement(linked, linked, a, c, True)
		doc = decode(linked)
		doc['replacements'][b] = a
		with self.assertRaises(ValueError):
			encode(doc)

	def test_auth_and_existing_edits(self):
		a, b, _, _, _ = self.ids
		with self.assertRaises(PermissionError):
			self.manager.edit_replacement(self.raw, a, b)
		self.access.unlock()
		self.manager.edit_label(self.manager.passkeys()[0], 'label')
		before = self.manager.snapshot()
		self.manager.edit_replacement(before, a, b)
		self.manager.edit_recovery(self.manager.passkeys()[0], 'registered')
		self.manager.edit_comment(self.manager.passkeys()[0], 'note')
		self.manager.add_manual_passkey('u2f', 'local-6', 'example.invalid', 'example.invalid', 'test')
		doc = decode(self.manager.snapshot())
		self.assertEqual(doc['replacements'], {a:b})
		self.assertEqual(doc['items'][0]['display_label'], 'label')
		self.assertEqual(doc['items'][0]['presence'], 'unknown')
		self.assertEqual(doc['items'][-1]['display_label'], '')
		with self.assertRaises(ValueError):
			self.manager.correct_manual_passkey(self.manager.passkeys()[0], 'other', 'other.invalid', 'other')
		self.access.lock()
		with self.assertRaises(PermissionError):
			self.manager.edit_replacement(encode(doc), a, b, True)


if __name__ == '__main__':
	unittest.main()
