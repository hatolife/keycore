import os
import unittest
from pathlib import Path
from playwright.sync_api import sync_playwright

ROOT=Path(__file__).resolve().parents[1]
TIMES=('created_at','registered_at','first_seen_at','last_verified_at','replaced_at','deleted_at','last_used_at')


def record(ident, device):
	return dict(id=ident*32, kind='u2f', device=device, service='example.invalid', rp_id='example.invalid', account='same', comment='', source='user', presence='unknown', pin_configured=None, recovery='pending', times=dict.fromkeys(TIMES), display_label='')


class RecoveryInventoryUiTest(unittest.TestCase):
	def setUp(self):
		self.pw=sync_playwright().start()
		self.addCleanup(self.pw.stop)
		self.browser=self.pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
		self.addCleanup(self.browser.close)
		self.page=self.browser.new_page(timezone_id='Asia/Tokyo')
		self.page.set_content('<div id="inventory"></div>')
		self.page.add_script_tag(content=(ROOT/'configurator/recovery_inventory.js').read_text())
		self.items=[record('1','old'),record('2','new')]
		self.doc=dict(version=3,items=self.items,replacements={self.items[0]['id']:self.items[1]['id']})

	def render(self, editable=False):
		self.page.evaluate('(args)=>renderRecoveryInventory(document.getElementById("inventory"),args.doc,args.editable?(expected,state)=>window.change=[expected,state]:null)',dict(doc=self.doc,editable=editable))

	def test_literal_text_and_links(self):
		self.items[0]['comment']='<img src=x onerror=alert(1)>'
		self.items[0]['times']['registered_at']=dict(value='2026-12-01',precision='day',source='user',confidence='reported')
		self.render()
		self.page.locator('summary').first.click()
		self.assertIn('<img src=x onerror=alert(1)>',self.page.locator('#inventory').inner_text())
		self.assertEqual(self.page.locator('#inventory img').count(),0)
		self.assertIn('2026-12-01（日付のみ / 利用者 / 申告）',self.page.locator('#inventory').inner_text())
		self.assertIn('作成日時: 不明',self.page.locator('#inventory').inner_text())
		self.assertIn('新: new / same',self.page.locator('#inventory').inner_text())
		self.assertEqual(self.page.locator('#inventory button').count(),0)

	def test_explicit_edit_and_clear(self):
		self.render(True)
		self.page.get_by_label('再登録の進捗').first.select_option('registered')
		self.page.locator('button').first.click()
		self.assertEqual(self.page.evaluate('window.change'),[self.items[0],'registered'])
		self.assertIn('未対応',self.page.locator('tbody tr').first.locator('td').nth(5).inner_text())
		self.page.evaluate('window.oldButton=document.querySelector("button"); window.change=null; renderRecoveryInventory(document.getElementById("inventory"),null); window.oldButton.click()')
		self.assertIsNone(self.page.evaluate('window.change'))
		self.assertEqual(self.page.locator('#inventory').inner_text(),'')
		self.assertEqual(self.page.locator('#inventory button').count(),0)

	def test_legacy_versions(self):
		for version in (1,2):
			self.doc=dict(version=version,items=[{k:v for k,v in i.items() if version!=1 or k!='display_label'} for i in self.items])
			self.render()
			self.assertEqual(self.page.locator('tbody tr').count(),2)
			self.assertIn('なし',self.page.locator('tbody tr').first.inner_text())

	def test_time_zone_and_sort(self):
		for item,value,precision in ((self.items[0],'2026-12-01','day'),(self.items[1],'2026-12-01T23:00:00Z','second')):
			item['times']['registered_at']=dict(value=value,precision=precision,source='user',confidence='reported')
		self.items.append(record('3','unknown'))
		self.render()
		rows=self.page.locator('tbody tr')
		self.assertIn('new',rows.first.inner_text())
		self.assertIn('unknown',rows.last.inner_text())
		self.page.locator('summary').first.click()
		self.assertIn('2026/12/02 08:00:00',rows.first.inner_text())
		self.assertIn('2026-12-01T23:00:00Z',rows.first.inner_text())
		self.page.get_by_label('並べ替え順').select_option('asc')
		self.assertIn('new',rows.first.inner_text())
		self.assertIn('unknown',rows.last.inner_text())
		self.page.get_by_label('日時の並べ替え').select_option('created_at')
		self.assertIn('old',rows.first.inner_text())

	def render_metadata(self):
		self.page.evaluate('(doc)=>{window.metadataChange=null;renderRecoveryInventory(document.getElementById("inventory"),doc,null,(...args)=>window.metadataChange=args)}',self.doc)

	def test_metadata_edit(self):
		self.items[0]['comment']='<img src=x>'
		self.items[0]['display_label']='旧ラベル'
		self.render_metadata()
		row=self.page.locator('tbody tr').first
		row.locator('summary').click()
		self.assertEqual(row.get_by_label('メモ',exact=True).input_value(),'<img src=x>')
		row.get_by_label('メモ',exact=True).fill('新メモ <tag>')
		row.get_by_label('表示ラベル',exact=True).fill('新ラベル')
		self.assertIsNone(self.page.evaluate('window.metadataChange'))
		row.get_by_role('button',name='付加情報を更新').click()
		self.assertEqual(self.page.evaluate('window.metadataChange'),[self.items[0],'新メモ <tag>','新ラベル'])
		self.assertIn('旧ラベル',row.inner_text())
		self.assertEqual(row.locator('img').count(),0)
		row.get_by_label('メモ',exact=True).fill('')
		row.get_by_label('表示ラベル',exact=True).fill('')
		row.get_by_role('button',name='付加情報を更新').click()
		self.assertEqual(self.page.evaluate('window.metadataChange'),[self.items[0],'',''])

	def test_metadata_validation(self):
		self.render_metadata()
		row=self.page.locator('tbody tr').first
		row.locator('summary').click()
		label=row.get_by_label('表示ラベル',exact=True)
		comment=row.get_by_label('メモ',exact=True)
		button=row.get_by_role('button',name='付加情報を更新')
		label.fill('😀'*129)
		button.click()
		self.assertIsNone(self.page.evaluate('window.metadataChange'))
		self.assertIn('128文字',row.get_by_role('status').inner_text())
		label.fill('😀'*128)
		comment.fill('x'*513)
		button.click()
		self.assertIsNone(self.page.evaluate('window.metadataChange'))
		comment.fill('x'*512)
		button.click()
		self.assertEqual(self.page.evaluate('window.metadataChange'),[self.items[0],'x'*512,'😀'*128])

	def test_metadata_stale_and_scope(self):
		self.items[1]['kind']='totp'
		self.doc=dict(version=1,items=[{k:v for k,v in item.items() if k!='display_label'} for item in self.items])
		self.render_metadata()
		self.assertEqual(self.page.get_by_role('button',name='付加情報を更新',include_hidden=True).count(),1)
		self.page.locator('summary').first.click()
		self.assertEqual(self.page.get_by_label('表示ラベル',exact=True).input_value(),'')
		self.page.evaluate('window.oldMetadataButton=document.querySelector("button");renderRecoveryInventory(document.getElementById("inventory"),null);window.oldMetadataButton.click()')
		self.assertIsNone(self.page.evaluate('window.metadataChange'))
		self.assertEqual(self.page.locator('#inventory').inner_text(),'')


if __name__ == '__main__':
	unittest.main()
