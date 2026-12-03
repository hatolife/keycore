import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import TIMES, decode, encode
from passkey_metadata import plan_comment, records


def record(ident, device='local-1', kind='fido2-discoverable'):
	return dict(id=ident*32, kind=kind, device=device, service='example.invalid', rp_id='example.invalid', account='same', comment='', source='user', presence='unknown', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES))


class MetadataTest(unittest.TestCase):
	def setUp(self):
		self.doc = dict(version=1, items=[record('1'), record('2'), record('3', 'local-2'), record('4', kind='totp')])
		self.raw = encode(self.doc)

	def test_exact_selection_and_roundtrip(self):
		selected = records(self.raw)[1]
		comment = '試験 "引用" \\ <tag>'
		updated = plan_comment(self.raw, selected, comment)
		expected = copy.deepcopy(self.doc)
		expected['items'][1]['comment'] = comment
		self.assertEqual(decode(updated), expected)
		self.assertEqual(decode(self.raw), self.doc)
		self.assertEqual(selected['comment'], '')
		self.assertEqual(plan_comment(updated, records(updated)[1], ''), self.raw)

	def test_stale_selection(self):
		selected = records(self.raw)[0]
		for field, value in (('device', 'local-2'), ('rp_id', 'other.invalid'), ('account', 'other'), ('presence', 'removed'), ('comment', 'other edit')):
			doc = copy.deepcopy(self.doc)
			doc['items'][0][field] = value
			with self.assertRaises(ValueError):
				plan_comment(encode(doc), selected, 'new')

	def test_removed_and_replaced(self):
		selected = records(self.raw)[0]
		doc = copy.deepcopy(self.doc)
		doc['items'][0]['presence'] = 'removed'
		removed = encode(doc)
		self.assertEqual(records(removed)[0]['presence'], 'removed')
		self.assertEqual(decode(plan_comment(removed, records(removed)[0], 'old'))['items'][0]['presence'], 'removed')
		doc['items'][0]['id'] = '5'*32
		with self.assertRaises(ValueError):
			plan_comment(encode(doc), selected, 'new')

	def test_invalid_comment(self):
		for comment in (None, 'x'*513, 'bad\x00', '\ud800'):
			with self.assertRaises(ValueError):
				plan_comment(self.raw, records(self.raw)[0], comment)

	def test_other_kind_and_invalid_selection(self):
		self.assertEqual(len(records(self.raw)), 3)
		for selected in (self.doc['items'][3], {}, None, {'id': '1'*32}):
			with self.assertRaises(ValueError):
				plan_comment(self.raw, selected, 'new')

	def test_corrupt_inventory(self):
		for raw in (b'{', b'{"version":1,"version":1,"items":[]}'):
			with self.assertRaises(ValueError):
				records(raw)
			with self.assertRaises(ValueError):
				plan_comment(raw, records(self.raw)[0], 'new')


if __name__ == '__main__':
	unittest.main()
