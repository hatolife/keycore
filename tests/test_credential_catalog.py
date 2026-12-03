from hashlib import sha256
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import CatalogError, Result as R, read_catalog


def rp(name):
	return {R.RP: {'id': name, 'name': '試験'}, R.RP_ID_HASH: sha256(name.encode()).digest()}


def credential(ident):
	return {R.USER: {'id': b'user', 'name': 'same', 'displayName': '表示名'}, R.CREDENTIAL_ID: {'id': ident, 'type': 'public-key'}, 8: {'public': 'unused'}}


class Mock:
	def __init__(self):
		self.rps = [rp('a.invalid'), rp('b.invalid')]
		self.creds = {self.rps[0][R.RP_ID_HASH]: [credential(b'one'), credential(b'two')], self.rps[1][R.RP_ID_HASH]: [credential(b'three')]}
		self.metadata = {R.EXISTING_CRED_COUNT: 3, R.MAX_REMAINING_COUNT: 5}
		self.calls = 0

	def get_metadata(self):
		self.calls += 1
		return self.metadata.copy()

	def enumerate_rps(self):
		return self.rps

	def enumerate_creds(self, rp_hash):
		return self.creds[rp_hash]


class CatalogTest(unittest.TestCase):
	def setUp(self):
		self.m = Mock()

	def test_multiple_rps_and_same_account(self):
		result = read_catalog(self.m)
		self.assertEqual((result.existing, result.remaining), (3, 5))
		self.assertEqual([c.credential_id for c in result.credentials], [b'one', b'two', b'three'])
		self.assertEqual([r['rp_id'] for r in result.display()], ['a.invalid', 'a.invalid', 'b.invalid'])
		self.assertEqual(set(result.display()[0]), {'rp_id', 'service', 'account', 'display_name'})
		self.assertNotIn('same', repr(result))
		self.assertNotIn('one', repr(result.credentials[0]))
		self.assertEqual(self.m.calls, 2)

	def test_empty(self):
		self.m.metadata[R.EXISTING_CRED_COUNT] = 0
		self.m.enumerate_rps = lambda: self.fail('unexpected enumeration')
		self.assertEqual(read_catalog(self.m).display(), [])

	def test_counts(self):
		for value in (True, -1, 2, 4, 1025, '3'):
			self.m.metadata[R.EXISTING_CRED_COUNT] = value
			with self.assertRaises(CatalogError):
				read_catalog(self.m)

	def test_changed_metadata(self):
		def metadata():
			self.m.calls += 1
			return {R.EXISTING_CRED_COUNT: 3, R.MAX_REMAINING_COUNT: 5-self.m.calls}
		self.m.get_metadata = metadata
		with self.assertRaises(CatalogError):
			read_catalog(self.m)

	def test_wrong_hash_and_duplicate_rp(self):
		original = self.m.rps[:]
		self.m.rps = [original[0], original[0]]
		with self.assertRaises(CatalogError):
			read_catalog(self.m)
		self.m.rps = original
		self.m.rps[0][R.RP_ID_HASH] = b'x'*32
		with self.assertRaises(CatalogError):
			read_catalog(self.m)

	def test_invalid_credentials(self):
		rows = self.m.creds[self.m.rps[0][R.RP_ID_HASH]]
		original = rows[0]
		for invalid in ({}, credential(b''), credential(b'two'), credential(b'x'*4097)):
			rows[0] = invalid
			with self.assertRaises(CatalogError):
				read_catalog(self.m)
		rows[0] = original
		original[R.USER]['id'] = b'x'*65
		with self.assertRaises(CatalogError):
			read_catalog(self.m)

	def test_optional_names_and_invalid_type(self):
		entry = self.m.creds[self.m.rps[0][R.RP_ID_HASH]][0]
		entry[R.USER] = {'id': b'user'}
		self.assertEqual(read_catalog(self.m).display()[0]['account'], '')
		entry[R.USER]['name'] = 'bad\x00'
		with self.assertRaises(CatalogError):
			read_catalog(self.m)
		entry[R.USER]['name'] = 'valid'
		entry[R.CREDENTIAL_ID]['type'] = 'invalid'
		with self.assertRaises(CatalogError):
			read_catalog(self.m)

	def test_empty_rp_and_transport_error(self):
		self.m.creds[self.m.rps[0][R.RP_ID_HASH]] = []
		with self.assertRaises(CatalogError):
			read_catalog(self.m)
		def broken(_):
			raise OSError('disconnected')
		self.m.enumerate_creds = broken
		with self.assertRaises(OSError):
			read_catalog(self.m)


if __name__ == '__main__':
	unittest.main()
