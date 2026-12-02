import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import TIMES, encode, decode, recovery_items


def record(kind='fido2-discoverable', ident='0'*32):
	return dict(id=ident, kind=kind, device='local-1', service='example.invalid', rp_id='example.invalid', account='test', comment='試験', source='user', presence='unknown', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES))


class InventoryTest(unittest.TestCase):
	def setUp(self):
		self.doc = dict(version=1, items=[record()])

	def test_times(self):
		t = self.doc['items'][0]['times']
		t['registered_at'] = dict(value='2026-12-01', precision='day', source='user', confidence='reported')
		t['first_seen_at'] = dict(value='2026-12-03T02:00:00Z', precision='second', source='host', confidence='verified')
		self.assertEqual(decode(encode(self.doc)), self.doc)
		self.assertIsNone(decode(encode(self.doc))['items'][0]['times']['created_at'])
		for v in ('2026-02-30', '2026-12-01T00:00:00Z'):
			t['registered_at']['value'] = v
			with self.assertRaises(ValueError):
				encode(self.doc)

	def test_forbidden(self):
		for key in ('secret', 'pin', 'seed', 'private_key', 'credential_id'):
			d = copy.deepcopy(self.doc)
			d['items'][0][key] = 'test'
			with self.assertRaises(ValueError):
				encode(d)
		with self.assertRaises(ValueError):
			decode(b'{"version":1,"version":1,"items":[]}')
		with self.assertRaises(ValueError):
			decode(b'['*10000)

	def test_pin(self):
		i = record('fido-pin')
		i.update(rp_id='', account='', pin_configured=True)
		self.doc['items'] = [i]
		self.assertEqual(decode(encode(self.doc)), self.doc)
		i['pin_configured'] = 1
		with self.assertRaises(ValueError):
			encode(self.doc)
		i['pin_configured'] = True
		i['rp_id'] = 'example.invalid'
		with self.assertRaises(ValueError):
			encode(self.doc)

	def test_recovery(self):
		i = record('u2f', '1'*32)
		i.update(presence='removed')
		self.doc['items'].append(i)
		before = encode(self.doc)
		self.assertEqual([r['id'] for r in recovery_items(decode(before))], ['0'*32])
		self.assertEqual(encode(self.doc), before)
		self.doc['items'].append(record())
		with self.assertRaises(ValueError):
			encode(self.doc)

	def test_empty_and_limits(self):
		self.assertEqual(decode(encode(dict(version=1, items=[])))['items'], [])
		for data in (b'x'*(1024*1024+1), b'{"version":true,"items":[]}'):
			with self.assertRaises(ValueError):
				decode(data)


if __name__ == '__main__':
	unittest.main()
