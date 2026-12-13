from dataclasses import replace
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_catalog import Catalog, Credential
from credential_inventory import encode as legacy_encode, decode as legacy_decode
from inventory_bindings import pack as legacy_pack, unpack as legacy_unpack, plan_bound_capture
from recovery_device_bindings import pack, unpack, plan_bound_device_association, plan_local_edit, plan_local_import, plan_detach_bindings, plan_known_device_rebind, plan_bound_device_capture
from recovery_device_inventory import decode, encode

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

	def test_edit_preserves_both_bindings(self):
		local = self.associate()
		inventory, bindings, check = unpack(local)
		doc = decode(inventory)
		doc['items'][0]['comment'] = 'note'
		edited = plan_local_edit(local, local, encode(doc))
		self.assertEqual(unpack(edited), (encode(doc), bindings, check))
		for mapping in ({}, {self.ident: B}, {self.ident: A, self.other_id: B}):
			changed = decode(inventory)
			changed['device_ids'] = mapping
			with self.assertRaises(ValueError):
				plan_local_edit(local, local, encode(changed))
		# 未対応でも内部照合済みの記録の識別情報は変更しない。
		doc['items'][1]['account'] = 'different'
		with self.assertRaises(ValueError):
			plan_local_edit(local, local, encode(doc))
		with self.assertRaises(ValueError):
			plan_local_edit(local, self.local, inventory)
		with self.assertRaises(ValueError):
			plan_local_edit(local, local, self.inventory)

	def test_import_preserves_public_mapping_only(self):
		local = self.associate()
		inventory, _, _ = unpack(local)
		imported = plan_local_import(self.local, self.local, inventory, True)
		self.assertEqual(unpack(imported), (inventory, {}, None))
		with self.assertRaises(ValueError):
			self.associate(imported, record=decode(inventory)['items'][0])
		for expected, confirmed, candidate in ((b'', True, inventory), (self.local, False, inventory), (self.local, 1, inventory), (self.local, True, local)):
			with self.assertRaises(ValueError):
				plan_local_import(self.local, expected, candidate, confirmed)

	def test_rekey_detach_preserves_inventory(self):
		local = self.associate()
		inventory, _, _ = unpack(local)
		for expected, key, confirmed in ((b'', KEY, True), (local, b'x'*32, True), (local, b'\0'*32, True), (local, KEY, False), (local, KEY, 1)):
			with self.assertRaises(ValueError):
				plan_detach_bindings(local, expected, key, confirmed)
		detached = plan_detach_bindings(local, local, KEY, True)
		self.assertEqual(unpack(detached), (inventory, {}, None))
		self.assertEqual(plan_detach_bindings(detached, detached, KEY, False), detached)
		with self.assertRaises(ValueError):
			self.associate(detached, record=decode(inventory)['items'][0])
		# 旧形式の再鍵化でも公開台帳は変更しない。
		self.assertEqual(unpack(plan_detach_bindings(self.local, self.local, KEY, True)), (self.inventory, {}, None))

	def test_rebind_known_device_after_rekey(self):
		local = self.associate()
		detached = plan_detach_bindings(local, local, KEY, True)
		inventory, _, _ = unpack(detached)
		doc = decode(inventory)
		record = doc['items'][0]
		new_key = b'n'*32
		args = dict(expected=detached, record=record, key=new_key, device_identity=DEVICE, recovery_id=A, selected=self.row, fresh_catalog=self.catalog, device='renamed', observed_at='2026-12-14T00:00:00Z', confirmed=True)
		rebound, ident = plan_known_device_rebind(detached, **args)
		self.assertEqual(ident, self.ident)
		updated, bindings, check = unpack(rebound)
		updated_doc = decode(updated)
		self.assertEqual(updated_doc['device_ids'], doc['device_ids'])
		self.assertEqual(updated_doc['items'][1], doc['items'][1])
		self.assertEqual(updated_doc['items'][0]['device'], record['device'])
		self.assertEqual(updated_doc['items'][0]['times']['first_seen_at'], record['times']['first_seen_at'])
		self.assertEqual(updated_doc['items'][0]['times']['last_verified_at']['value'], args['observed_at'])
		self.assertEqual(len(bindings), 1)
		self.assertNotEqual(check, self.check)
		self.assertEqual(self.associate(rebound, key=new_key, record=updated_doc['items'][0], device='renamed'), rebound)
		for changes in (dict(expected=b''), dict(recovery_id=B), dict(confirmed=False), dict(record=dict(record, comment='changed')), dict(record=doc['items'][1], selected=self.other), dict(fresh_catalog=Catalog(0, 0, ())), dict(observed_at='2026-12-12T00:00:00Z')):
			with self.subTest(changes=tuple(changes)), self.assertRaises(ValueError):
				plan_known_device_rebind(detached, **dict(args, **changes))
		with self.assertRaises(ValueError):
			plan_known_device_rebind(rebound, **dict(args, expected=rebound, record=updated_doc['items'][0]))
		with self.assertRaises(ValueError):
			plan_known_device_rebind(self.local, **dict(args, expected=self.local, record=self.record))

	def capture(self, local, **changes):
		args = dict(expected=local, key=KEY, device_identity=DEVICE, recovery_id=A, selected=self.row, fresh_catalog=self.catalog, device='same', observed_at=WHEN, confirmed=True)
		args.update(changes)
		return plan_bound_device_capture(local, **args)

	def test_capture_new_device_record(self):
		empty = legacy_pack(legacy_encode(dict(version=1, items=[])), {})
		local, ident = self.capture(empty)
		inventory, bindings, check = unpack(local)
		doc = decode(inventory)
		self.assertEqual(doc['device_ids'], {ident: A})
		self.assertEqual(doc['items'][0]['display_label'], '')
		self.assertEqual(doc['items'][0]['times']['first_seen_at']['value'], WHEN)
		self.assertEqual(len(bindings), 1)
		self.assertIsNotNone(check)
		# 同名別個体の資格情報を独立して取り込み、既存の対応は保持する。
		new, other = self.capture(local, device_identity=b'e'*32, recovery_id=B)
		self.assertNotEqual(ident, other)
		new_doc = decode(unpack(new)[0])
		self.assertEqual(new_doc['device_ids'], {ident: A, other: B})
		self.assertEqual(new_doc['items'][0], doc['items'][0])
		with self.assertRaises(ValueError):
			legacy_unpack(new)

	def test_capture_refresh_known_device(self):
		local = self.associate()
		before, bindings, check = unpack(local)
		before_doc = decode(before)
		when = '2026-12-14T00:00:00Z'
		new, ident = self.capture(local, device='renamed', observed_at=when)
		self.assertEqual(ident, self.ident)
		inventory, new_bindings, new_check = unpack(new)
		expected = decode(before)
		expected['items'][0]['times']['last_verified_at']['value'] = when
		self.assertEqual(decode(inventory), expected)
		self.assertEqual((new_bindings, new_check), (bindings, check))
		self.assertEqual(decode(before), before_doc)
		for changes in (dict(recovery_id=B), dict(expected=b''), dict(key=b'x'*32), dict(confirmed=False), dict(observed_at='2026-12-12T00:00:00Z'), dict(fresh_catalog=Catalog(0, 0, ())), dict(fresh_catalog=Catalog(2, 0, (self.row, self.row))), dict(selected=replace(self.row, account='other'), fresh_catalog=Catalog(1, 0, (replace(self.row, account='other'),))), dict(selected=self.other)):
			with self.subTest(changes=tuple(changes)), self.assertRaises(ValueError):
				self.capture(local, **changes)
		# 対応表のない旧記録は明示関連付けなしに更新しない。
		with self.assertRaises(ValueError):
			self.capture(self.local)
		doc = decode(before)
		doc['items'][0]['presence'] = 'removed'
		removed = pack(encode(doc), bindings, check)
		with self.assertRaises(ValueError):
			self.capture(removed)

	def test_capture_new_record_into_existing_v4(self):
		local = self.associate()
		before, bindings, check = unpack(local)
		row = replace(self.row, credential_id=b'new')
		new, ident = self.capture(local, selected=row, fresh_catalog=Catalog(1, 0, (row,)))
		doc = decode(unpack(new)[0])
		old = decode(before)
		self.assertEqual(doc['items'][:-1], old['items'])
		self.assertEqual(doc['device_ids'], dict(old['device_ids'], **{ident: A}))
		self.assertEqual(doc['replacements'], old['replacements'])
		self.assertNotIn(self.other_id, doc['device_ids'])
		self.assertEqual(unpack(new)[2], check)
		self.assertEqual(len(unpack(new)[1]), len(bindings)+1)


if __name__ == '__main__':
	unittest.main()
