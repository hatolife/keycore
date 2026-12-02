import json
import unittest
from test_keymap_history import History, image, DATE
from test_credential_inventory import record
from selective_backup import export, decode, plan_import


class BackupTest(unittest.TestCase):
	def setUp(self):
		self.h = History(image(4), saved_at=DATE)
		self.rev = self.h.save(image(8), 'Test', saved_at=DATE)
		self.i = dict(version=1, items=[record()])
		self.empty = dict(version=1, items=[])

	def test_selection(self):
		data = export(['revision'], self.h, self.i, self.rev)
		self.assertEqual(set(decode(data)), {'revision'})
		self.assertNotIn(b'example.invalid', data)
		with self.assertRaises(ValueError):
			export(['keyboard','revision'], self.h, self.i, self.rev)
		with self.assertRaises(ValueError):
			plan_import(data, ['inventory'], self.h, self.i)

	def test_revision(self):
		source = History(image(9), 'Import', 'note', DATE)
		data = export(['revision'], source, revision=1)
		p = plan_import(data, ['revision'], self.h, self.i, target=self.rev)
		h = History.decode(p['after'][0])
		self.assertEqual((h.active,h.get(self.rev).image,h.get(self.rev).saved_at),(1,image(9),DATE))
		self.assertEqual(p['before'][1],p['after'][1])
		self.assertEqual(self.h.get(self.rev).image,image(8))
		with self.assertRaises(ValueError):
			plan_import(data,['revision'],self.h,self.i,target=1)
		self.h.protect(self.rev,True)
		with self.assertRaises(ValueError):
			plan_import(data,['revision'],self.h,self.i,target=self.rev)

	def test_inventory(self):
		data = export(['keyboard','inventory'], self.h, self.empty)
		p = plan_import(data,['inventory'],self.h,self.i)
		self.assertEqual(p['after'][0],p['before'][0])
		self.assertEqual(json.loads(p['after'][1]),self.empty)
		self.assertEqual(len(self.i['items']),1)

	def test_whole_history(self):
		source = History(image(9), saved_at=DATE)
		source.save(image(4),'Old',saved_at=DATE)
		data = export(['keyboard'],source)
		h = History.decode(plan_import(data,['keyboard'],self.h,self.i)['after'][0])
		self.assertEqual(h.get(h.active).image,image(4))
		self.h.protect(self.rev,True)
		with self.assertRaises(ValueError):
			plan_import(data,['keyboard'],self.h,self.i)
		with self.assertRaises(ValueError):
			plan_import(export(['keyboard'],History(image(9,8),saved_at=DATE)),['keyboard'],self.h,self.i)

	def test_invalid_unselected_and_limit(self):
		data = json.loads(export(['keyboard','inventory'],self.h,self.i))
		data['sections']['inventory']['items'][0]['seed']='test'
		with self.assertRaises(ValueError):
			plan_import(json.dumps(data).encode(),['keyboard'],self.h,self.i)
		for u in (9,10,11):
			self.h.save(image(u),str(u),saved_at=DATE)
		source = History(image(12),saved_at=DATE)
		with self.assertRaises(ValueError):
			plan_import(export(['revision'],source,revision=1),['revision'],self.h,self.i)
		self.assertEqual(len(self.h.items),5)


if __name__ == '__main__':
	unittest.main()
