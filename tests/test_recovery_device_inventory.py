import copy
from pathlib import Path
import sys
import unittest
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from credential_inventory import TIMES, decode as decode_legacy, encode as encode_legacy
from recovery_device_inventory import encode, decode, plan_associate_device_id, validate_association_transition

A='kc1-00112233445566778899aabbccddeeff'
B='kc1-00112233445566778899aabbccddee00'


def fixture(version):
	items=[dict(id=str(i)*32, kind='fido2-discoverable', device='same', service='Example', rp_id='example.invalid', account='test', comment='', source='device', presence='present', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES)) for i in range(1,4)]
	if version >= 2:
		for item in items:
			item['display_label']=''
	doc=dict(version=version, items=items)
	if version >= 3:
		doc['replacements']={items[0]['id']:items[1]['id']}
	if version == 4:
		doc['device_ids']={items[0]['id']:A}
	return doc


class RecoveryDeviceInventoryTest(unittest.TestCase):
	def test_migration(self):
		for version in (1,2,3,4):
			doc=fixture(version)
			raw=encode(doc)
			self.assertEqual(decode(raw),doc)
			result=decode(plan_associate_device_id(raw,raw,doc['items'][1],B,True))
			self.assertEqual(result['version'],4)
			mapping={doc['items'][1]['id']:B}
			if version==4:
				mapping[doc['items'][0]['id']]=A
			self.assertEqual(result['device_ids'],mapping)
			self.assertEqual(result['replacements'],doc.get('replacements',{}))
			self.assertNotIn(doc['items'][2]['id'],result['device_ids'])
			self.assertEqual(decode(raw),doc)
			for old,new in zip(doc['items'],result['items']):
				self.assertEqual(dict(old,display_label=old.get('display_label','')),new)

	def test_invalid_mapping(self):
		for mapping in ([],None,{'9'*32:A},{'1'*32:'kc1-'+'0'*32},{'1'*32:A.upper()},{'1'*32:A+'\n'},{'1'*32:None},{'1'*32:'0'*32}):
			doc=fixture(4);doc['device_ids']=mapping
			with self.assertRaises(ValueError):
				encode(doc)
		doc=fixture(3);doc['device_ids']={}
		with self.assertRaises(ValueError):
			encode(doc)
		doc=fixture(4);del doc['device_ids']
		with self.assertRaises(ValueError):
			encode(doc)
		raw=encode(fixture(4))
		with self.assertRaises(ValueError):
			decode(raw.replace(b'"device_ids":{',b'"device_ids":{"'+b'1'*32+b'":"'+A.encode()+b'",'))

	def test_association_and_edits(self):
		doc=fixture(4);raw=encode(doc);item=doc['items'][0]
		self.assertEqual(plan_associate_device_id(raw,raw,item,A,True),raw)
		for expected,record,ident,confirmed in ((raw,item,B,True),(b'',item,A,True),(raw,item,A,False),(raw,dict(item,device='other'),A,True)):
			with self.assertRaises(ValueError):
				plan_associate_device_id(raw,expected,record,ident,confirmed)
		for change in (dict(source='user'),dict(presence='removed'),dict(presence='unknown')):
			copydoc=copy.deepcopy(doc);copydoc['items'][1].update(change);before=encode(copydoc)
			with self.assertRaises(ValueError):
				plan_associate_device_id(before,before,copydoc['items'][1],B,True)

	def test_transition_and_legacy_boundary(self):
		doc=fixture(4);raw=encode(doc)
		changed=copy.deepcopy(doc);changed['items'][0]['comment']='note'
		validate_association_transition(raw,encode(changed))
		for mapping in ({},{'1'*32:B},{'1'*32:A,'2'*32:B}):
			changed=copy.deepcopy(doc);changed['device_ids']=mapping
			with self.assertRaises(ValueError):
				validate_association_transition(raw,encode(changed))
		changed=copy.deepcopy(doc);changed['items'][0]['account']='other'
		with self.assertRaises(ValueError):
			validate_association_transition(raw,encode(changed))
		legacy=encode(fixture(3))
		with self.assertRaises(ValueError):
			validate_association_transition(raw,legacy)
		with self.assertRaises(ValueError):
			validate_association_transition(legacy,raw)
		for version in (1,2,3):
			old=fixture(version)
			self.assertEqual(encode(old),encode_legacy(old))
			self.assertEqual(decode_legacy(encode(old)),old)
		# 全言語・UIが揃うまでは既存製品codecでv4を受理しない。
		with self.assertRaises(ValueError):
			decode_legacy(raw)
		with self.assertRaises(ValueError):
			encode_legacy(doc)


if __name__=='__main__':
	unittest.main()
