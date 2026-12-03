import json
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import Catalog, Credential
from credential_inventory import decode, encode
from inventory_bindings import binding_tag, pack, unpack, plan_bound_capture, plan_local_edit, plan_local_import
from inventory_device_metadata import plan_device_metadata


class BindingsTest(unittest.TestCase):
	def setUp(self):
		self.empty = encode(dict(version=1, items=[]))
		self.local = pack(self.empty, {})
		self.key = b'k'*32
		self.device = b'd'*32
		self.credential = Credential('example.invalid', 'Example', 'same', '', b'user-handle', b'credential-id')
		self.date = '2026-12-03T00:00:00Z'

	def capture(self, local=None, **changes):
		if local is None:
			local = self.local
		args = dict(expected=local, key=self.key, device_identity=self.device, selected=self.credential, fresh_catalog=Catalog(1, 1, (self.credential,)), device='local-1', observed_at=self.date, confirmed=True)
		args.update(changes)
		return plan_bound_capture(local, **args)

	def test_persistent_capture(self):
		local, ident = self.capture()
		inventory, bindings, key_check = unpack(local)
		self.assertEqual(len(bindings), 1)
		self.assertNotIn(b'credential-id', local)
		self.assertNotIn(b'user-handle', local)
		self.assertNotIn(next(iter(bindings)).encode(), inventory)
		new, again = self.capture(pack(inventory, bindings, key_check), observed_at='2026-12-04T00:00:00Z')
		self.assertEqual(again, ident)
		items = decode(unpack(new)[0])['items']
		self.assertEqual(len(items), 1)
		self.assertEqual(items[0]['times']['first_seen_at']['value'], self.date)
		self.assertEqual(items[0]['times']['last_verified_at']['value'], '2026-12-04T00:00:00Z')

	def test_distinct_identity(self):
		local, ident = self.capture()
		for change in (dict(device_identity=b'e'*32), dict(selected=Credential('example.invalid','Example','same','',b'user-handle',b'other-id'))):
			if 'selected' in change:
				change['fresh_catalog'] = Catalog(1, 1, (change['selected'],))
			new, other = self.capture(local, **change)
			self.assertNotEqual(ident, other)
			self.assertEqual(len(unpack(new)[1]), 2)
		self.assertNotEqual(binding_tag(self.key, self.device, self.credential), binding_tag(b'z'*32, self.device, self.credential))

	def test_stale_and_conflicting(self):
		local, ident = self.capture()
		for change in (dict(expected=self.local), dict(confirmed=False), dict(fresh_catalog=Catalog(0, 1, ())), dict(observed_at='2026-12-02T00:00:00Z'), dict(device='other'), dict(key=b'\0'*32), dict(key=b'z'*32)):
			with self.assertRaises(ValueError):
				self.capture(local, **change)
		inventory, bindings, key_check = unpack(local)
		doc = decode(inventory)
		doc['items'][0]['presence'] = 'removed'
		with self.assertRaises(ValueError):
			self.capture(pack(encode(doc), bindings, key_check))

	def test_edit_import_and_invalid_storage(self):
		local, ident = self.capture()
		inventory, bindings, key_check = unpack(local)
		doc = decode(inventory)
		doc['items'][0]['comment'] = 'note'
		edited = plan_local_edit(local, local, encode(doc))
		self.assertEqual(unpack(edited)[1], bindings)
		self.assertEqual(unpack(plan_local_import(edited, edited, inventory, True))[1], {})
		doc['items'][0]['account'] = 'other'
		with self.assertRaises(ValueError):
			plan_local_edit(local, local, encode(doc))
		for data in (inventory, b'{"version":1,"version":1}', json.dumps(dict(version=1, inventory=decode(inventory), bindings={'0'*64:'9'*32}, key_check=key_check)).encode()):
			with self.assertRaises(ValueError):
				unpack(data)
		with self.assertRaises(ValueError):
			decode(local)

	def test_pin_and_otp_metadata(self):
		def add(raw, kind, **changes):
			args = dict(expected=raw, kind=kind, device='local-1', service='', account='', configured=True, observed_at=self.date, confirmed=True)
			args.update(changes)
			return plan_device_metadata(raw, **args)
		pin, ident = add(self.empty, 'fido-pin')
		item = decode(pin)['items'][0]
		self.assertTrue(item['pin_configured'])
		with self.assertRaises(ValueError):
			add(pin, 'fido-pin')
		changed, same = add(pin, 'fido-pin', selected=item, configured=False)
		self.assertEqual(ident, same)
		self.assertFalse(decode(changed)['items'][0]['pin_configured'])
		self.assertEqual(decode(changed)['items'][0]['presence'], 'unknown')
		otp, _ = add(changed, 'totp', configured=None, account='same', service='Example')
		self.assertEqual(len(decode(otp)['items']), 2)
		for kind, changes in (('hotp', dict(configured=None)), ('totp', dict(account='same')), ('manager-pin', dict(account='same')), ('fido-pin', dict(configured=None)), ('fido-pin', dict(confirmed=False))):
			with self.assertRaises(ValueError):
				add(self.empty, kind, **changes)


if __name__ == '__main__':
	unittest.main()
