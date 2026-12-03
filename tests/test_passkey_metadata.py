import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import TIMES, decode, encode
from passkey_metadata import plan_comment, plan_label, records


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

	def test_label_migration(self):
		selected = records(self.raw)[1]
		self.assertEqual(plan_label(self.raw, selected, ''), self.raw)
		updated = plan_label(self.raw, selected, '仕事用')
		expected = copy.deepcopy(self.doc)
		expected['version'] = 2
		for item in expected['items']:
			item['display_label'] = ''
		expected['items'][1]['display_label'] = '仕事用'
		self.assertEqual(decode(updated), expected)
		self.assertEqual(decode(self.raw), self.doc)
		with self.assertRaises(ValueError):
			plan_label(updated, selected, 'stale')
		edited = plan_comment(updated, records(updated)[1], 'note')
		self.assertEqual(records(edited)[1]['display_label'], '仕事用')
		cleared = plan_label(edited, records(edited)[1], '')
		self.assertEqual(records(cleared)[1]['comment'], 'note')
		self.assertEqual(decode(cleared)['version'], 2)

	def test_label_schema(self):
		for value in (None, 'x'*129, 'bad\x00', '\ud800'):
			with self.assertRaises(ValueError):
				plan_label(self.raw, records(self.raw)[0], value)
		with self.assertRaises(ValueError):
			plan_label(self.raw, self.doc['items'][3], 'invalid')
		doc = decode(plan_label(self.raw, records(self.raw)[0], 'label'))
		doc['items'][3]['display_label'] = 'invalid'
		with self.assertRaises(ValueError):
			encode(doc)
		doc['items'][3]['display_label'] = ''
		del doc['items'][0]['display_label']
		with self.assertRaises(ValueError):
			encode(doc)
		doc = copy.deepcopy(self.doc)
		doc['items'][0]['display_label'] = ''
		with self.assertRaises(ValueError):
			encode(doc)
		doc = copy.deepcopy(self.doc)
		doc['version'] = 3
		with self.assertRaises(ValueError):
			encode(doc)

	def test_backup_roundtrip(self):
		import struct
		import zlib
		from keymap_history import History
		from selective_backup import export, decode as decode_backup, plan_import
		image = struct.pack('<4sBBHI', b'KCKM', 1, 1, 1, 7) + bytes([4,0,0,0])
		history = History(image + struct.pack('<I', zlib.crc32(image)), saved_at='2026-12-03T00:00:00Z')
		updated = plan_label(self.raw, records(self.raw)[0], '仕事用')
		updated = plan_comment(updated, records(updated)[0], '備考')
		data = export(['inventory'], inventory=decode(updated))
		self.assertEqual(decode_backup(data)['inventory'], decode(updated))
		plan = plan_import(data, ['inventory'], history, self.doc)
		self.assertEqual(plan['before'], (history.encode(), self.raw))
		self.assertEqual(plan['after'], (history.encode(), updated))
		self.assertEqual(encode(self.doc), self.raw)

	def test_corrupt_inventory(self):
		for raw in (b'{', b'{"version":1,"version":1,"items":[]}'):
			with self.assertRaises(ValueError):
				records(raw)
			with self.assertRaises(ValueError):
				plan_comment(raw, records(self.raw)[0], 'new')


if __name__ == '__main__':
	unittest.main()
