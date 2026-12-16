import os
import json
from pathlib import Path
import re
import unittest
import subprocess
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]


class InventoryManagerUiTest(unittest.TestCase):
	def setUp(self):
		self.pw = sync_playwright().start()
		self.addCleanup(self.pw.stop)
		self.browser = self.pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'), args=['--no-sandbox'])
		self.addCleanup(self.browser.close)
		self.page = self.browser.new_page()
		self.page.set_content('<main id="manager"></main>')
		for path in ('backup_document.js', 'recovery_inventory.js', 'manager-inventory.js'):
			self.page.add_script_tag(content=(ROOT/'configurator'/path).read_text(encoding='utf-8'))
		cpp = (ROOT/'tests/manager_inventory_fixture.hpp').read_text(encoding='utf-8')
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

	@unittest.skipUnless(os.environ.get('KEYCORE_BOUND_METADATA_TEST'), 'requires the Mbed TLS test executable')
	def test_native_bound_metadata(self):
		# 通信部分だけを無通信のパイプに差し替え、認証済みの本体ルート・保存庫・個体照合はC++で処理する。
		with subprocess.Popen([os.environ['KEYCORE_BOUND_METADATA_TEST'], '--bound-ui'], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as worker:
			calls=[]
			def exchange(route, body):
				cmd={'/api/v1/inventory-read':b'R','/api/v1/inventory-metadata-edit':b'E'}[route]
				calls.append(cmd)
				self.assertLessEqual(len(body),2600)
				worker.stdin.write(cmd+len(body).to_bytes(2,'little')+bytes(body))
				worker.stdin.flush()
				prefix=worker.stdout.read(2)
				self.assertEqual(len(prefix),2)
				size=int.from_bytes(prefix,'little')
				self.assertLessEqual(size,4100)
				raw=worker.stdout.read(size)
				self.assertEqual(len(raw),size)
				return list(raw)
			try:
				self.page.expose_function('nativeExchange', exchange)
				self.page.evaluate('''()=>{
					window.ui.clear();
					window.client=createInventoryManager(async(path,body)=>new Uint8Array(await nativeExchange(path,Array.from(body))),RecoveryBackup.decodeInventory);
					window.ui=mountInventoryManager(document.getElementById('manager'),client);
				}''')
				self.load()
				self.page.locator('summary').first.click()
				self.assertIn('台帳ID: '+'1'*32,self.page.locator('details').inner_text())
				self.assertIn('作成日時: 不明',self.page.locator('details').inner_text())
				self.assertIn('登録日時: 不明',self.page.locator('details').inner_text())
				self.assertIn('2026-12-03T00:00:00Z',self.page.locator('details').inner_text())
				self.page.get_by_label('メモ',exact=True).fill('note')
				self.page.get_by_label('表示ラベル',exact=True).fill('work')
				self.page.get_by_role('button',name='付加情報を更新').click()
				self.page.get_by_text('保存しました。',exact=True).wait_for()
				self.assertEqual(self.page.locator('summary').inner_text(),'work')
				self.page.locator('summary').click()
				self.assertEqual(self.page.get_by_label('メモ',exact=True).input_value(),'note')
				self.assertNotIn('kc1-',self.page.locator('main').inner_text())
				self.assertEqual(calls,[b'R',b'E',b'R'])
				self.page.evaluate('ui.clear()')
				self.assertEqual(self.page.locator('main').inner_text(),'')
				worker.stdin.write(b'Q')
				worker.stdin.flush()
				self.assertEqual(worker.wait(timeout=10),0)
			finally:
				if worker.poll() is None:
					worker.kill()

	def test_generated_secure_pages(self):
		import hashlib
		import base64
		for name in ('inventory', 'full'):
			with self.subTest(name=name):
				h=(ROOT/f'keycore/include/keycore/manager_{name}_ui_generated.hpp').read_text(encoding='utf-8')
				script=re.search(r'<script>(.*?)</script>',h,re.DOTALL).group(1)
				self.assertIn('hash[]="'+base64.b64encode(hashlib.sha256(script.encode()).digest()).decode()+'"',h)
				self.page.set_content('<meta name="keycore-csrf" content="0123456789abcdef0123456789abcdef"><main id="editor"></main><div id="inventory"></div><div id="oath"></div><div id="passkeys"></div>')
				self.page.evaluate("""([script,before,after])=>{
					window.calls=[];window.buffers=[];window.failEdit=false;window.saved=false;
					const request=async(path,o)=>{
						if(o.referrerPolicy!=='same-origin'||o.mode!=='same-origin'||o.headers['X-KeyCore-CSRF']!=='0123456789abcdef0123456789abcdef')throw Error('boundary');
						calls.push(path);buffers.push(o.body);let b=new Uint8Array(0);
						if(path.endsWith('owner-login-begin'))b=Uint8Array.of(1,0,0,0);
						else if(path.endsWith('owner-authenticate')||path.endsWith('vault-unlock')||path.endsWith('owner-logout')){}
						else if(path.endsWith('inventory-read')){const raw=new TextEncoder().encode(JSON.stringify(saved?after:before));b=new Uint8Array(raw.length+4);new DataView(b.buffer).setUint32(0,saved?2:1,true);b.set(raw,4);}
						else if(path.endsWith('inventory-metadata-edit')){saved=true;if(failEdit)throw Error('lost');}
						else throw Error(path);
						return new Response(b,{status:200,headers:{'Content-Type':'application/octet-stream','Content-Length':String(b.length)}});
					};
					const context={location:{protocol:'https:'},isSecureContext:true};
					new Function('globalThis','location','window','fetch',script)(context,context.location,{isSecureContext:true,addEventListener:(...a)=>window.addEventListener(...a)},request);
				}""",[script,self.before,self.after])
				button=lambda name: self.page.get_by_role('button',name=name,exact=True)
				password=self.page.locator('#editor input').first
				self.assertTrue(button('認証情報台帳へ').is_disabled())
				password.fill('testpass');button('ログイン').click();button('保存庫解除').wait_for()
				self.assertTrue(button('認証情報台帳へ').is_disabled())
				password.fill('testpass');button('保存庫解除').click();button('認証情報台帳へ').click()
				self.assertTrue(button('ログアウト').is_disabled());self.assertEqual(self.page.locator('#oath').inner_text(),'')
				button('認証情報台帳を取得').click();self.page.locator('#inventory summary').first.wait_for()
				self.page.locator('#inventory summary').first.click();self.page.get_by_label('メモ',exact=True).fill('note <tag>');self.page.get_by_label('表示ラベル',exact=True).fill('work')
				self.page.evaluate('failEdit=true');button('付加情報を更新').click()
				self.page.get_by_text('更新結果を確認できません。再送せず台帳を手動で再取得してください。',exact=True).wait_for()
				self.assertEqual(self.page.evaluate("calls.filter(x=>x.endsWith('metadata-edit')).length"),1)
				self.assertEqual(self.page.locator('#inventory summary').count(),0)
				button('認証情報台帳を取得').click();self.page.locator('#inventory summary').first.wait_for();self.assertEqual(self.page.locator('#inventory summary').first.inner_text(),'work')
				button('所有者画面に戻る').click();self.assertEqual(self.page.locator('#inventory').inner_text(),'');self.assertTrue(button('認証情報台帳へ').is_disabled())
				button('ログアウト').click();self.assertTrue(button('保存庫解除').is_disabled());self.assertTrue(self.page.evaluate('buffers.every(b=>b.every(x=>x===0))'))


if __name__ == '__main__':
	unittest.main()
