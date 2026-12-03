import unittest
import test_inventory_capture
from credential_inventory import decode, plan_replacement
from credential_catalog import Catalog, Credential
from manager_inventory import ManagerInventory


class CaptureMetadataTest(unittest.TestCase):
	def setUp(self):
		# 既存の模擬CTAPカタログと接続・認証の準備を利用する。
		self.fixture = test_inventory_capture.InventoryCaptureTest()
		self.fixture.setUp()
		self.fixture.unlock()

	def test_capture_with_metadata(self):
		f = self.fixture
		ident = f.capture(comment='試験 <tag>', display_label='仕事用')
		doc = decode(f.manager.snapshot())
		self.assertEqual(doc['version'], 2)
		self.assertEqual(len(doc['items']), 1)
		item = doc['items'][0]
		self.assertEqual((item['id'], item['comment'], item['display_label']), (ident, '試験 <tag>', '仕事用'))
		self.assertIsNone(item['times']['created_at'])
		self.assertIsNone(item['times']['registered_at'])
		self.assertNotIn(b'private-', f.manager.snapshot())

	def test_comment_only_preserves_v1(self):
		f = self.fixture
		f.capture(comment='note')
		doc = decode(f.manager.snapshot())
		self.assertEqual(doc['version'], 1)
		self.assertEqual(doc['items'][0]['comment'], 'note')
		self.assertNotIn('display_label', doc['items'][0])

	def test_invalid_metadata_consumes_selection_without_insert(self):
		f = self.fixture
		for comment, label in (('valid', 'x'*129), ('x'*513, 'valid'), ('valid', None), ('bad\x00', 'valid')):
			f.handle = f.manager.begin_passkey_capture(f.connection, f.catalog)[0]['handle']
			with self.assertRaises(ValueError):
				f.capture(comment=comment, display_label=label)
			self.assertEqual(f.manager.snapshot(), f.raw)
			with self.assertRaises(ValueError):
				f.capture(comment='valid', display_label='valid')
			self.assertEqual(f.manager.snapshot(), f.raw)

	def test_stale_catalog_and_auth(self):
		f = self.fixture
		other = Credential('example.invalid', 'Example', 'same', 'Display', b'other-user', b'other-id')
		with self.assertRaises(ValueError):
			f.capture(fresh_catalog=Catalog(1, 3, (other,)), display_label='wrong')
		self.assertEqual(f.manager.snapshot(), f.raw)
		f.handle = f.manager.begin_passkey_capture(f.connection, f.catalog)[0]['handle']
		f.access.lock()
		with self.assertRaises(PermissionError):
			f.capture(display_label='locked')
		f.access.unlock()
		with self.assertRaises(ValueError):
			f.capture(display_label='stale')
		self.assertEqual(f.manager.snapshot(), f.raw)

	def test_stale_inventory_preserves_other_edit(self):
		f = self.fixture
		f.manager.add_manual_passkey('u2f', 'local-1', 'Example', 'example.invalid', 'same')
		before = f.manager.snapshot()
		with self.assertRaises(ValueError):
			f.capture(comment='stale', display_label='stale')
		self.assertEqual(f.manager.snapshot(), before)

	def test_same_account_and_v3_history(self):
		f = self.fixture
		old = f.capture(comment='old', display_label='old label')
		before = f.manager.snapshot()
		f.access.connection_changed(True)
		f.access.unlock()
		f.connection = object()
		other = Credential('example.invalid', 'Example', 'same', 'Display', b'other-user', b'other-id')
		f.catalog = Catalog(1, 3, (other,))
		f.handle = f.manager.begin_passkey_capture(f.connection, f.catalog)[0]['handle']
		new = f.capture(expected=before, device='local-2', comment='new', display_label='new label')
		raw = f.manager.snapshot()
		linked = plan_replacement(raw, raw, old, new)
		f.manager = ManagerInventory(f.access, linked)
		third_credential = Credential('example.invalid', 'Example', 'same', 'Display', b'third-user', b'third-id')
		f.catalog = Catalog(2, 2, (other, third_credential))
		f.handle = f.manager.begin_passkey_capture(f.connection, f.catalog)[1]['handle']
		third = f.capture(expected=linked, device='local-2', comment='third', display_label='third label')
		doc = decode(f.manager.snapshot())
		self.assertEqual(doc['version'], 3)
		self.assertEqual(doc['replacements'], {old: new})
		self.assertEqual(doc['items'][:2], decode(linked)['items'])
		self.assertEqual(doc['items'][2]['id'], third)
		self.assertEqual(doc['items'][2]['display_label'], 'third label')


if __name__ == '__main__':
	unittest.main()
