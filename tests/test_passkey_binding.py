from dataclasses import replace
import json
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import Credential
from credential_inventory import TIMES, decode, encode
from passkey_binding import EMPTY_BINDINGS, plan_binding, resolve_binding, validate_bindings


class BindingTest(unittest.TestCase):
	def setUp(self):
		self.key = bytes(range(32))
		self.device = b'fake-device-id-1'
		self.credential = Credential('example.invalid', 'Example', 'same', 'Display', b'private-user', b'private-credential')
		self.ids = ('1'*32, '2'*32)
		self.doc = dict(version=2, items=[dict(id=i, kind='fido2-discoverable', device='same name', service='Example', rp_id='example.invalid', account='same', comment='', display_label='', source='device', presence='present', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES)) for i in self.ids])
		self.inventory = encode(self.doc)
		self.bindings = plan_binding(self.inventory, EMPTY_BINDINGS, self.ids[0], self.key, self.device, self.credential)

	def resolve(self, credential=None, device=None, inventory=None, bindings=None, key=None):
		return resolve_binding(self.inventory if inventory is None else inventory, self.bindings if bindings is None else bindings, self.key if key is None else key, self.device if device is None else device, self.credential if credential is None else credential)

	def test_reload_and_no_raw_identifiers(self):
		validate_bindings(self.inventory, self.bindings)
		self.assertEqual(self.resolve(bindings=bytes(bytearray(self.bindings)))['id'], self.ids[0])
		for value in (self.device, self.credential.credential_id, self.credential.user_id, self.key.hex().encode(), b'example.invalid'):
			self.assertNotIn(value, self.bindings)
		self.assertIsNone(self.resolve(bindings=EMPTY_BINDINGS))

	def test_wrong_identity(self):
		self.assertIsNone(self.resolve(device=b'fake-device-id-2'))
		for change in (dict(credential_id=b'other'), dict(user_id=b'other'), dict(rp_id='other.invalid')):
			self.assertIsNone(self.resolve(credential=replace(self.credential, **change)))
		with self.assertRaises(ValueError):
			self.resolve(key=b'x'*32)

	def test_duplicate_and_distinct_credentials(self):
		with self.assertRaises(ValueError):
			plan_binding(self.inventory, self.bindings, self.ids[1], self.key, self.device, self.credential)
		other = replace(self.credential, credential_id=b'other')
		bound = plan_binding(self.inventory, self.bindings, self.ids[1], self.key, self.device, other)
		self.assertEqual(self.resolve(credential=other, bindings=bound)['id'], self.ids[1])
		self.assertEqual(self.resolve(bindings=bound)['id'], self.ids[0])

	def test_metadata_and_removed(self):
		doc = decode(self.inventory)
		doc['items'][0].update(comment='new', display_label='label', device='renamed')
		self.assertEqual(self.resolve(inventory=encode(doc), credential=replace(self.credential, account='renamed'))['comment'], 'new')
		doc['items'][0]['presence'] = 'removed'
		self.assertIsNone(self.resolve(inventory=encode(doc)))
		with self.assertRaises(ValueError):
			plan_binding(encode(doc), self.bindings, self.ids[1], self.key, self.device, self.credential)

	def test_corrupt_and_orphan(self):
		for data in (b'{', b'{"version":1,"version":1,"bindings":{}}', b'{"version":true,"key_check":null,"bindings":{}}', b'{"version":1,"key_check":null,"bindings":{"'+self.ids[0].encode()+b'":"'+b'a'*64+b'"}}', b'x'*(128*1024+1)):
			with self.assertRaises(ValueError):
				self.resolve(bindings=data)
		doc = decode(self.inventory)
		doc['items'].pop(0)
		with self.assertRaises(ValueError):
			self.resolve(inventory=encode(doc))

	def test_swapped_tag_is_not_match(self):
		doc = json.loads(self.bindings)
		doc['bindings'][self.ids[1]] = doc['bindings'].pop(self.ids[0])
		self.assertIsNone(self.resolve(bindings=json.dumps(doc).encode()))

	def test_invalid_context(self):
		for changes in (dict(key=b'short'), dict(device=b''), dict(credential=replace(self.credential, credential_id=b'')), dict(credential=replace(self.credential, user_id=b''))):
			with self.assertRaises(ValueError):
				self.resolve(**changes)
		doc = decode(self.inventory)
		doc['items'][1]['source'] = 'user'
		with self.assertRaises(ValueError):
			plan_binding(encode(doc), self.bindings, self.ids[1], self.key, self.device, replace(self.credential, credential_id=b'other'))


if __name__ == '__main__':
	unittest.main()
