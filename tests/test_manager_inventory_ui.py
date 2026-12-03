import json
from pathlib import Path
import re
import unittest
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]


class InventoryManagerUiTest(unittest.TestCase):
	def setUp(self):
		self.pw = sync_playwright().start()
		self.addCleanup(self.pw.stop)
		self.browser = self.pw.chromium.launch(executable_path='/usr/bin/chromium', args=['--no-sandbox'])
		self.addCleanup(self.browser.close)
		self.page = self.browser.new_page()
		self.page.set_content('<main id="manager"></main>')
		for path in ('backup_document.js', 'recovery_inventory.js', 'manager-inventory.js'):
			self.page.add_script_tag(content=(ROOT/'configurator'/path).read_text(encoding='utf-8'))
		cpp = (ROOT/'tests/manager_vault_inventory.cpp').read_text(encoding='utf-8')
		self.before, self.after = [json.loads(re.search(r'constexpr char '+name+r'Doc\[\]=R"json\((.*?)\)json";',cpp,re.DOTALL).group(1))['inventory'] for name in ('before','after')]
		self.page.evaluate('''([before,after])=>{
			window.before=before;window.after=after;window.saved=false;window.calls=[];window.buffers=[];window.failEdit=false;window.delayRead=false;
			window.reply=(doc,generation)=>{const raw=new TextEncoder().encode(typeof doc==='string'?doc:JSON.stringify(doc));const b=new Uint8Array(4+raw.length);new DataView(b.buffer).setUint32(0,generation,true);b.set(raw,4);buffers.push(b);return b;};
			window.request=async(path,body)=>{
				calls.push([path,Array.from(body)]);buffers.push(body);
				if(path.endsWith('-read')){if(delayRead){await new Promise(resolve=>window.resumeRead=resolve);}return reply(saved?after:before,saved?2:1);}
				if(path.endsWith('-metadata-edit')){if(failEdit){throw Error('Lost response');}saved=true;return new Uint8Array(0);}
				throw Error('Unexpected route');
			};
			window.client=createInventoryManager(request,RecoveryBackup.decodeInventory);window.ui=mountInventoryManager(document.getElementById('manager'),client);
		}''', [self.before,self.after])

	def load(self):
		self.page.get_by_role('button',name='認証情報台帳を取得').click()
		self.page.locator('summary').first.wait_for()

	def edit(self):
		self.page.locator('summary').first.click()
		self.page.get_by_label('メモ',exact=True).fill('note <tag>')
		self.page.get_by_label('表示ラベル',exact=True).fill('work')
		self.page.get_by_role('button',name='付加情報を更新').click()

	def test_edit_wire_and_reload(self):
		self.load(); self.edit()
		self.page.get_by_text('保存しました。',exact=True).wait_for()
		self.assertEqual(self.page.locator('summary').first.inner_text(),'work')
		calls=self.page.evaluate('calls')
		self.assertEqual([i[0] for i in calls],['/api/v1/inventory-read','/api/v1/inventory-metadata-edit','/api/v1/inventory-read'])
		self.assertEqual(bytes(calls[1][1]), b'\x01\0\0\0'+b'1'*32+b'\x0a\0\x04\0note <tag>work')
		self.assertTrue(self.page.evaluate('buffers.every(b=>b.every(x=>x===0))'))
		self.page.locator('summary').first.click()
		self.assertIn('note <tag>',self.page.locator('#manager').inner_text())
		self.assertEqual(self.page.locator('#manager tag').count(),0)

	def test_result_unknown_no_retry(self):
		self.load(); self.page.evaluate('failEdit=true'); self.edit()
		self.page.get_by_text('更新結果を確認できません。再送せず台帳を手動で再取得してください。',exact=True).wait_for()
		self.assertEqual(self.page.locator('summary').count(),0)
		self.assertEqual(len(self.page.evaluate('calls')),2)
		self.load(); self.assertEqual(len(self.page.evaluate('calls')),3)

	def test_close_during_read(self):
		self.page.evaluate('delayRead=true'); self.page.get_by_role('button',name='認証情報台帳を取得').click()
		self.page.wait_for_function('typeof window.resumeRead==="function"')
		self.page.evaluate('ui.clear();resumeRead()')
		self.page.wait_for_function('buffers.length===2 && buffers.every(b=>b.every(x=>x===0))')
		self.assertEqual(self.page.locator('#manager').inner_text(),'')

	def test_stale_selection_and_invalid_response(self):
		result=self.page.evaluate('''async()=>{
			const a=await client.refresh();const b=await client.refresh();
			const stale=await client.edit(a,a.inventory.items[0],'note','label');
			const bad=await client.edit(b,{...b.inventory.items[0],account:'other'},'note','label');
			const invalid=createInventoryManager(async()=>reply('{"version":1,"version":1,"items":[]}',1),RecoveryBackup.decodeInventory);
			const leaked=createInventoryManager(async()=>reply({version:1,items:[],bindings:{}},1),RecoveryBackup.decodeInventory);
			return [stale.status,bad.status,await invalid.refresh(),await leaked.refresh(),calls.length];
		}''')
		self.assertEqual(result,['denied','denied',None,None,2])


if __name__ == '__main__':
	unittest.main()
