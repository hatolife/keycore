import os
from pathlib import Path
import unittest
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]
A = 'kc1-00112233445566778899aabbccddeeff'
B = 'kc1-00112233445566778899aabbccddee00'


def fixture(version):
	items = [dict(id=str(i)*32, kind='u2f', device=name, service='Example', rp_id='example.invalid', account=str(i), display_label='', presence='present', times=dict(registered_at=None,last_verified_at=None)) for i,name in enumerate(('same','same','renamed','same','id:'+A),1)]
	doc = dict(version=version,items=items,replacements={})
	if version == 4:
		doc['device_ids'] = {'1'*32:A,'2'*32:B,'3'*32:A}
	return doc


class RecoveryDeviceScopeTest(unittest.TestCase):
	def setUp(self):
		self.pw = sync_playwright().start()
		self.addCleanup(self.pw.stop)
		self.browser = self.pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM','/usr/bin/chromium'),args=['--no-sandbox'])
		self.addCleanup(self.browser.close)
		self.page = self.browser.new_page()
		self.page.set_content('<main></main>')
		self.page.add_script_tag(path=str(ROOT/'configurator/recovery_revocation.js'))

	def render(self,version):
		self.page.evaluate('doc=>{window.inventory=doc;window.dispose=renderRecoveryRevocation(document.querySelector("main"),doc);}',fixture(version))
		self.select = self.page.locator('main > select')
		self.rows = self.page.locator('tbody tr')

	def assert_rows(self,*ids):
		self.assertEqual(self.rows.count(),len(ids))
		for row,i in zip(self.rows.all(),ids):
			self.assertIn(str(i)*32,row.inner_text())

	def test_groups(self):
		self.render(4)
		self.assertEqual(self.select.locator('option').count(),5)
		self.assert_rows()
		self.select.select_option('id:'+A)
		self.assert_rows(1,3)
		self.assertIn('renamed',self.select.locator('option:checked').inner_text())
		self.assertIn(A,self.rows.nth(1).inner_text())
		self.select.select_option('id:'+B)
		self.assert_rows(2)
		self.select.select_option('name:same')
		self.assert_rows(4)
		self.assertIn('個体ID: 不明',self.rows.first.inner_text())
		self.select.select_option('name:id:'+A)
		self.assert_rows(5)
		self.select.select_option('')
		self.assert_rows()

	def test_progress_and_scope(self):
		self.render(4)
		self.select.select_option('id:'+A)
		self.rows.first.locator('select').select_option('checking')
		self.rows.first.locator('button').click()
		self.page.evaluate('()=>{window.old=document.querySelector("tbody button");document.querySelector("tbody select").value="deferred";}')
		self.select.select_option('id:'+B)
		self.page.evaluate('old.click()')
		self.assertEqual(self.rows.first.locator('select').input_value(),'pending')
		self.select.select_option('id:'+A)
		self.assertEqual(self.rows.first.locator('select').input_value(),'checking')
		self.page.locator('details summary').click()
		self.page.get_by_label('候補を表示 '+'1'*32).uncheck()
		self.assert_rows(3)
		self.select.select_option('name:same')
		self.assert_rows(4)
		self.select.select_option('id:'+A)
		self.assert_rows(3)
		self.page.locator('details summary').click()
		self.page.get_by_role('button',name='全候補を表示').click()
		self.assert_rows(1,3)
		self.assertEqual(self.rows.first.locator('select').input_value(),'checking')
		self.assertEqual(self.page.evaluate('inventory'),fixture(4))
		self.page.evaluate('dispose();old.click()')
		self.assertEqual(self.page.locator('main').inner_text(),'')

	def test_legacy(self):
		for version in (1,2,3):
			self.render(version)
			self.assertEqual(self.select.get_attribute('aria-label'),'紛失機器の表示名')
			self.select.select_option('same')
			self.assert_rows(1,2,4)
			self.select.select_option('id:'+A)
			self.assert_rows(5)


if __name__ == '__main__':
	unittest.main()
