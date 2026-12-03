from dataclasses import replace
import unittest
from test_credential_catalog import Mock
from credential_catalog import read_catalog
from credential_selection import CredentialSelection, DeleteIntent, SelectionError


class SelectionTest(unittest.TestCase):
	def setUp(self):
		self.device = object()
		self.mock = Mock()
		self.catalog = read_catalog(self.mock)
		self.selection = CredentialSelection()
		self.rows = self.selection.refresh(self.device, self.catalog)

	def prepare(self):
		return self.selection.prepare_delete(self.device, self.rows[1]['handle'], True)

	def test_exact_selection_and_single_use(self):
		self.assertEqual(len({r['handle'] for r in self.rows}), 3)
		self.assertNotIn('credential_id', self.rows[1])
		self.assertNotIn('user_id', self.rows[1])
		intent = self.prepare()
		self.assertEqual(len(intent.target), 64)
		self.assertEqual(self.selection.consume_delete(self.device, intent, self.catalog).credential_id, b'two')
		with self.assertRaises(SelectionError):
			self.selection.consume_delete(self.device, intent, self.catalog)
		with self.assertRaises(SelectionError):
			self.prepare()

	def test_confirmation_and_connection(self):
		for connection, handle, confirmed in ((self.device, self.rows[1]['handle'], False), (self.device, self.rows[1]['handle'], 1), (object(), self.rows[1]['handle'], True), (self.device, 'bad', True)):
			with self.assertRaises(SelectionError):
				self.selection.prepare_delete(connection, handle, confirmed)
		intent = self.prepare()
		with self.assertRaises(SelectionError):
			self.selection.consume_delete(object(), intent, self.catalog)
		with self.assertRaises(SelectionError):
			self.selection.consume_delete(self.device, intent, self.catalog)

	def test_refresh_and_invalidate(self):
		intent = self.prepare()
		rows = self.selection.refresh(self.device, self.catalog)
		self.assertNotEqual(rows[1]['handle'], self.rows[1]['handle'])
		with self.assertRaises(SelectionError):
			self.prepare()
		with self.assertRaises(SelectionError):
			self.selection.consume_delete(self.device, intent, self.catalog)
		self.rows = self.selection.refresh(self.device, self.catalog)
		intent = self.prepare()
		self.selection.invalidate()
		with self.assertRaises(SelectionError):
			self.selection.consume_delete(self.device, intent, self.catalog)

	def test_changed_record_or_replaced_key(self):
		for update in ({'user_id': b'other'}, {'rp_id': 'other.invalid'}, {'credential_id': b'new'}, {'account': 'changed'}, {'display_name': 'changed'}):
			self.rows = self.selection.refresh(self.device, self.catalog)
			intent = self.prepare()
			items = list(self.catalog.credentials)
			items[1] = replace(items[1], **update)
			fresh = replace(self.catalog, credentials=tuple(items))
			with self.assertRaises(SelectionError):
				self.selection.consume_delete(self.device, intent, fresh)

	def test_wrong_intent_and_reordering(self):
		intent = self.prepare()
		with self.assertRaises(SelectionError):
			self.selection.consume_delete(self.device, DeleteIntent(), self.catalog)
		with self.assertRaises(SelectionError):
			self.selection.consume_delete(self.device, intent, self.catalog)
		self.rows = self.selection.refresh(self.device, self.catalog)
		intent = self.prepare()
		fresh = replace(self.catalog, credentials=tuple(reversed(self.catalog.credentials)))
		self.assertEqual(self.selection.consume_delete(self.device, intent, fresh).credential_id, b'two')

	def test_second_intent_revokes_first(self):
		first = self.prepare()
		second = self.selection.prepare_delete(self.device, self.rows[0]['handle'], True)
		self.assertNotEqual(first.target, second.target)
		with self.assertRaises(SelectionError):
			self.selection.consume_delete(self.device, first, self.catalog)
		with self.assertRaises(SelectionError):
			self.selection.consume_delete(self.device, second, self.catalog)


if __name__ == '__main__':
	unittest.main()
