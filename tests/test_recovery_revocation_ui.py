import unittest
from pathlib import Path
from playwright.sync_api import sync_playwright
from test_recovery_inventory_ui import record

ROOT = Path(__file__).resolve().parents[1]


class RevocationTest(unittest.TestCase):
	def setUp(self):
		self.pw = sync_playwright().start()
		self.addCleanup(self.pw.stop)
		self.browser = self.pw.chromium.launch(executable_path='/usr/bin/chromium', args=['--no-sandbox'])
		self.addCleanup(self.browser.close)
		self.page = self.browser.new_page()
		self.page.set_content('<main></main>')
		self.page.add_script_tag(path=str(ROOT/'configurator/recovery_revocation.js'))
		self.items = [record('1','lost'), record('2','other'), record('3','lost'), record('4','lost'), record('5','lost')]
		self.items[0].update(service='<img src=x>', rp_id='evil.invalid', recovery='old-registration-removed', presence='removed')
		self.items[2].update(kind='totp', rp_id='', service='Unknown', account='second')
		self.items[3].update(kind='fido-pin', rp_id='', account='', service='', pin_configured=True)
		self.items[4].update(kind='hotp', rp_id='', service='', account='')
		self.items[0]['times']['last_verified_at'] = dict(value='2026-12-01',precision='day',source='user',confidence='reported')
		self.page.evaluate('items=>{window.inventory={version:3,items,replacements:{}};renderRecoveryRevocation(document.querySelector("main"),inventory)}',self.items)
		self.device = self.page.get_by_label('紛失機器の表示名')
		self.rows = self.page.locator('tbody tr')

	def test_scope_and_unknown(self):
		self.assertEqual(self.rows.count(),0)
		self.device.select_option('lost')
		self.assertEqual(self.rows.count(),4)
		self.assertIn('2026-12-01',self.rows.first.inner_text())
		self.assertIn('台帳上の存在状態: removed',self.rows.first.inner_text())
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'pending')
		self.assertIn('未収録',self.page.locator('main').inner_text())
		self.assertIn('同じ機器名',self.page.locator('main').inner_text())
		self.assertIn('旧OTPシードを失効',self.rows.nth(1).inner_text())
		self.assertIn('旧OTPシードを失効',self.rows.nth(3).inner_text())
		self.assertEqual(self.rows.nth(2).locator('option[value=confirmed]').count(),0)
		self.assertIn('不明',self.rows.nth(3).inner_text())
		self.assertEqual(self.page.locator('img,a').count(),0)
		self.assertIn('<img src=x>',self.rows.first.inner_text())
		self.device.select_option('other')
		self.assertEqual(self.rows.count(),1)
		self.assertIn(self.items[1]['id'],self.rows.first.inner_text())

	def test_confirm_and_switch(self):
		self.device.select_option('lost')
		row = self.rows.first
		choice = row.get_by_role('combobox')
		choice.select_option('confirmed')
		row.get_by_role('button').click()
		self.assertIn('確認が必要',row.inner_text())
		row.get_by_role('checkbox').check()
		row.get_by_role('button').click()
		self.assertIn('サービス側失効確認済み（利用者申告）',row.locator('td').last.locator('div').first.inner_text())
		self.assertFalse(row.get_by_role('checkbox').is_checked())
		self.device.select_option('other')
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'pending')
		self.device.select_option('lost')
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'confirmed')
		self.assertEqual(self.page.evaluate('inventory.items[0].recovery'),'old-registration-removed')
		self.assertEqual(self.page.evaluate('inventory.items[1].recovery'),'pending')

	def test_stale_ui(self):
		self.device.select_option('lost')
		self.page.evaluate('''()=>{window.old=document.querySelector('tbody button');window.oldChoice=document.querySelector('tbody select');oldChoice.value='checking';}''')
		self.device.select_option('other')
		self.page.evaluate('old.click()')
		self.device.select_option('lost')
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'pending')
		self.rows.first.get_by_role('combobox').select_option('deferred')
		self.rows.first.get_by_role('button').click()
		self.page.evaluate('renderRecoveryRevocation(document.querySelector("main"),inventory);old.click()')
		self.device.select_option('lost')
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'pending')


if __name__ == '__main__':
	unittest.main()
