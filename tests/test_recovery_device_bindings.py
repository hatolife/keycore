from dataclasses import replace
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import Catalog, Credential
from credential_inventory import encode as legacy_encode, decode as legacy_decode
from inventory_bindings import pack as legacy_pack, unpack as legacy_unpack, plan_bound_capture
from recovery_device_bindings import pack, unpack, plan_bound_device_association
from recovery_device_inventory import decode

KEY = b'k'*32
DEVICE = b'd'*32
A = 'kc1-'+'1'*32
B = 'kc1-'+'2'*32
WHEN = '2026-12-13T00:00:00Z'


class RecoveryDeviceBindingsTest(unittest.TestCase):
	def setUp(self):
		self.row = Credential('example.invalid', 'Example', 'account', '', b'user', b'credential')
		self.other = replace(self.row, credential_id=b'other')
		self.catalog = Catalog(2, 0, (self.row, self.other))
		local = legacy_pack(legacy_encode(dict(version=1, items=[])), {})
		local, self.ident = plan_bound_capture(local, local, KEY, DEVICE, self.row, self.catalog, 'same', WHEN, True)
		self.local, self.other_id = plan_bound_capture(local, local, KEY, DEVICE, self.other, self.catalog, 'same', WHEN, True)
		self.inventory, self.bindings, self.check = legacy_unpack(self.local)
		self.record = legacy_decode(self.inventory)['items'][0]

	def associate(self, local=None, **kwargs):
		if local is None:
			local = self.local
		args = dict(expected=local, key=KEY, device_identity=DEVICE, recovery_id=A, record=self.record, selected=self.row, fresh_catalog=self.catalog, device='same', confirmed=True)
		args.update(kwargs)
		return plan_bound_device_association(local, **args)

	def test_single_migration_and_idempotence(self):
		candidate = self.associate()
		inventory, bindings, check = unpack(candidate)
		doc = decode(inventory)
		self.assertEqual(doc['device_ids'], {self.ident: A})
		self.assertEqual(doc['replacements'], {})
		self.assertEqual(doc['items'], [dict(item, display_label='') for item in legacy_decode(self.inventory)['items']])
		self.assertEqual((bindings, check), (self.bindings, self.check))
		self.assertEqual(self.associate(candidate, record=doc['items'][0], device='renamed'), candidate)
		with self.assertRaises(ValueError):
			legacy_unpack(candidate)
		with self.assertRaises(ValueError):
			legacy_pack(inventory, bindings, check)

	def test_second_mapping_and_conflict(self):
		candidate = self.associate()
		doc = decode(unpack(candidate)[0])
		with self.assertRaises(ValueError):
			self.associate(candidate, record=doc['items'][0], recovery_id=B)
		# 同じ認証済み個体の別資格情報だけを追加し、先の対応を保持する。
		both = self.associate(candidate, record=doc['items'][1], selected=self.other)
		self.assertEqual(decode(unpack(both)[0])['device_ids'], {self.ident: A, self.other_id: A})

	def test_stale_and_wrong_observation(self):
		for changes in (dict(expected=b''), dict(confirmed=False), dict(confirmed=1), dict(key=b'x'*32), dict(device_identity=b'x'*32), dict(recovery_id='kc1-'+'0'*32), dict(device='renamed'), dict(record=dict(self.record, comment='edited')), dict(selected=self.other), dict(selected=replace(self.row, user_id=b'other')), dict(fresh_catalog=Catalog(1, 0, (self.other,))), dict(fresh_catalog=Catalog(2, 0, (self.row, self.row)))):
			with self.subTest(changes=tuple(changes)), self.assertRaises(ValueError):
				self.associate(**changes)

	def test_unbound_removed_and_corrupt(self):
		with self.assertRaises(ValueError):
			self.associate(legacy_pack(self.inventory, {}))
		doc = legacy_decode(self.inventory)
		doc['items'][0]['presence'] = 'removed'
		removed = legacy_pack(legacy_encode(doc), self.bindings, self.check)
		with self.assertRaises(ValueError):
			self.associate(removed, record=doc['items'][0])
		for bad in (self.local[:-1], self.local.replace(b'"version":1', b'"version":1,"version":1', 1), legacy_pack(self.inventory, self.bindings, '0'*64)):
			with self.assertRaises(ValueError):
				self.associate(bad)

	def test_legacy_codec_unchanged(self):
		self.assertEqual(pack(self.inventory, self.bindings, self.check), self.local)
		self.assertEqual(unpack(self.local), legacy_unpack(self.local))


if __name__ == '__main__':
	unittest.main()
