import unittest
import hashlib
import os
from pathlib import Path
from playwright.sync_api import sync_playwright
from test_recovery_inventory_ui import record

ROOT = Path(__file__).resolve().parents[1]


class RevocationTest(unittest.TestCase):
	def setUp(self):
		self.pw = sync_playwright().start()
		self.addCleanup(self.pw.stop)
		self.browser = self.pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'), args=['--no-sandbox'])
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

	def test_same_name_scope(self):
		self.device.select_option('lost')
		self.rows.first.get_by_role('combobox').select_option('checking')
		self.rows.first.get_by_role('button').click()
		self.page.get_by_text('対象候補の絞り込み',exact=False).click()
		self.page.evaluate('''()=>{window.oldButton=document.querySelector('tbody button');window.oldChoice=document.querySelector('tbody select');oldChoice.value='unknown';}''')
		self.page.get_by_role('button',name='全候補を非表示').click()
		self.assertEqual(self.rows.count(),0)
		self.page.evaluate('oldButton.click()')
		self.page.get_by_label('候補を表示 '+self.items[2]['id']).check()
		self.assertEqual(self.rows.count(),1)
		self.assertIn(self.items[2]['id'],self.rows.first.inner_text())
		self.rows.first.get_by_role('combobox').select_option('deferred')
		self.rows.first.get_by_role('button').click()
		self.page.evaluate('window.oldScope=document.querySelector("input[aria-label^=候補を表示]")')
		self.device.select_option('other')
		self.page.evaluate('oldScope.checked=true;oldScope.dispatchEvent(new Event("change"))')
		self.assertEqual(self.rows.count(),1)
		self.device.select_option('lost')
		self.assertEqual(self.rows.count(),1)
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'deferred')
		self.page.get_by_text('対象候補の絞り込み',exact=False).click()
		self.page.get_by_role('button',name='全候補を表示').click()
		self.assertEqual(self.rows.count(),4)
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'checking')
		self.assertEqual(self.rows.nth(1).get_by_role('combobox').input_value(),'deferred')
		self.device.select_option('')
		self.assertEqual(self.rows.count(),0)
		self.assertEqual(self.page.locator('input[aria-label^="候補を表示"]').count(),0)

	def test_fixed_official_links(self):
		self.page.evaluate('''()=>{inventory.items[0].rp_id='github.com';inventory.items[1].rp_id='accounts.google.com';inventory.items[2].rp_id='google.com';inventory.items[4].rp_id='github.com.example.invalid';renderRecoveryRevocation(document.querySelector('main'),inventory);}''')
		self.device.select_option('lost')
		links=self.page.locator('a')
		self.assertEqual(links.count(),2)
		self.assertEqual(links.first.get_attribute('href'),'https://github.com/settings/security')
		for a in links.all():
			self.assertEqual(a.get_attribute('rel'),'noopener noreferrer')
			self.assertEqual(a.get_attribute('referrerpolicy'),'no-referrer')
			self.assertEqual(a.get_attribute('target'),'_blank')
			self.assertNotIn(self.items[0]['id'],a.get_attribute('href'))
		self.device.select_option('other')
		self.assertEqual(links.count(),2)
		self.assertEqual(links.first.get_attribute('href'),'https://myaccount.google.com/signinoptions/passkeys')
		for rp in ('github.com@evil.invalid','github.com.example.invalid','GITHUB.COM','__proto__','https://github.com'):
			self.page.evaluate('(rp)=>{inventory.items[1].rp_id=rp;renderRecoveryRevocation(document.querySelector("main"),inventory);}',rp)
			self.device.select_option('other')
			self.assertEqual(links.count(),0)

	def enable_progress(self):
		# この環境はfile/HTTPナビゲーションを拒否するため、SHA-256と暗号アダプターのみを模擬する。
		self.page.expose_function('testDigest',lambda data:list(hashlib.sha256(bytes(data)).digest()))
		self.page.evaluate('''()=>{
			Object.defineProperty(crypto,'subtle',{value:{digest:async (name,data)=>Uint8Array.from(await testDigest(Array.from(data))).buffer}});
			window.saved=null;window.delay=false;window.released=false;
			window.dispose=renderRecoveryRevocation(document.querySelector('main'),inventory,{
				MAX_CIPHER:1024,
				async encryptProgress(plain,password){window.plain=plain;window.saved=plain.slice();if(delay){await new Promise(resolve=>window.release=resolve);}window.released=true;return window.cipher=new Uint8Array([9,8,7]);},
				async decryptProgress(cipher,password){window.importedCipher=cipher;if(password==='wrong'){throw Error('bad password');}return window.importedPlain=saved.slice();}
			});
		}''')
		self.device.select_option('lost')

	def set_progress(self, value):
		self.rows.first.get_by_role('combobox').select_option(value)
		self.rows.first.get_by_role('button').click()

	def test_encrypted_progress_roundtrip(self):
		self.enable_progress()
		self.set_progress('checking')
		self.page.get_by_text('対象候補の絞り込み',exact=False).click()
		self.page.get_by_label('候補を表示 '+self.items[0]['id']).uncheck()
		self.assertEqual(self.rows.count(),3)
		password=self.page.get_by_label('進捗ファイルのパスフレーズ')
		confirm=self.page.get_by_label('保存用パスフレーズの再入力')
		password.fill('test-long-password');confirm.fill('test-long-password')
		self.page.get_by_role('button',name='進捗を暗号化して保存').click()
		link=self.page.get_by_role('link',name='keycore-revocation-progress.pgp');link.wait_for()
		self.assertTrue(link.get_attribute('href').startswith('blob:'))
		self.assertTrue(self.page.evaluate('plain.every(x=>x===0)&&cipher.every(x=>x===0)'))
		self.assertEqual(password.input_value(),'')
		self.page.get_by_label('候補を表示 '+self.items[0]['id']).check()
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'checking')
		self.set_progress('deferred')
		self.assertEqual(link.count(),0)
		def load(pwd,ack=True):
			self.page.get_by_label('暗号化進捗ファイル').set_input_files(dict(name='fixture.pgp',mimeType='application/octet-stream',buffer=b'test'))
			password.fill(pwd)
			if ack:self.page.get_by_label('現在の台帳への進捗置換を確認した').check()
			self.page.get_by_role('button',name='進捗を復号して置換').click()
			self.page.wait_for_function('!Array.from(document.querySelectorAll("fieldset button")).some(b=>b.disabled)')
		load('test-long-password',False)
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'deferred')
		load('wrong')
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'deferred')
		self.assertTrue(self.page.evaluate('importedCipher.every(x=>x===0)'))
		load('test-long-password')
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'checking')
		self.assertTrue(self.page.evaluate('importedPlain.every(x=>x===0)&&importedCipher.every(x=>x===0)'))
		self.set_progress('deferred');self.page.evaluate('saved[8]^=1');load('test-long-password')
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'deferred')

	def test_stale_encrypted_progress(self):
		self.enable_progress();self.set_progress('checking')
		self.page.evaluate('delay=true')
		def start():
			self.page.get_by_label('進捗ファイルのパスフレーズ').fill('test-long-password')
			self.page.get_by_label('保存用パスフレーズの再入力').fill('test-long-password')
			self.page.get_by_role('button',name='進捗を暗号化して保存').click()
			self.page.wait_for_function('typeof release==="function"')
		start();self.set_progress('deferred');self.page.evaluate('release()')
		self.page.wait_for_function('released&&cipher.every(x=>x===0)')
		self.assertEqual(self.page.get_by_role('link').count(),0)
		self.page.evaluate('release=null;released=false');start();self.page.evaluate('dispose();release()')
		self.page.wait_for_function('released&&cipher.every(x=>x===0)')
		self.assertEqual(self.page.locator('main').inner_text(),'')
		self.assertTrue(self.page.evaluate('plain.every(x=>x===0)'))

	def test_progress_read_stops_without_replacing_existing_state(self):
		self.enable_progress()
		self.set_progress('checking')
		self.page.evaluate("""()=>{
			window.cancelledReads=0;window.progressChunk=null;
			File.prototype.stream=function(){
				const name=this.name,size=this.size;
				return new ReadableStream({
					start(c){window.progressChunk=new Uint8Array(name==='long.pgp'?size+1:1).fill(3);c.enqueue(progressChunk);if(name==='short.pgp')c.close();},
					cancel(){++window.cancelledReads;}
				});
			};
		}""")
		load=self.page.get_by_role('button',name='進捗を復号して置換')

		def start(name):
			self.page.evaluate('window.progressChunk=null')
			self.page.get_by_label('暗号化進捗ファイル').set_input_files(dict(name=name,mimeType='application/octet-stream',buffer=b'test'))
			self.page.get_by_label('進捗ファイルのパスフレーズ').fill('test-long-password')
			self.page.get_by_label('現在の台帳への進捗置換を確認した').check()
			load.click()
			self.page.wait_for_function('progressChunk?.every(x=>x===0)')

		for name in ['short.pgp','long.pgp']:
			start(name)
			self.page.wait_for_function('!document.querySelector("fieldset button").disabled')
			self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'checking')
		self.assertEqual(self.page.evaluate('cancelledReads'),1)
		start('slow.pgp')
		self.set_progress('deferred')
		self.page.wait_for_function('cancelledReads===2 && !document.querySelector("fieldset button").disabled')
		self.assertEqual(self.rows.first.get_by_role('combobox').input_value(),'deferred')
		start('slow.pgp')
		self.page.evaluate('dispose()')
		self.page.wait_for_function('cancelledReads===3')
		self.assertEqual(self.page.locator('main').inner_text(),'')
		self.assertTrue(self.page.evaluate('typeof importedCipher==="undefined"'))

if __name__ == '__main__':
	unittest.main()
