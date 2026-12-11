"""復元元ファイルの実DOM操作と選択式復元クライアントを検証する。"""
import os
from pathlib import Path
import unittest

from playwright.sync_api import sync_playwright, expect

ROOT = Path(__file__).resolve().parents[1]


class HistoryRestoreUiTest(unittest.TestCase):
	def setUp(self):
		self.pw = sync_playwright().start()
		self.addCleanup(self.pw.stop)
		self.browser = self.pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'), args=['--no-sandbox'])
		self.addCleanup(self.browser.close)
		self.page = self.browser.new_page()
		self.page.set_content('<main id="restore"></main>')
		self.page.add_script_tag(content=(ROOT/'configurator/manager-history-restore.js').read_text(encoding='utf-8'))
		self.page.evaluate('''()=>{
			window.calls=[];window.buffers=[];window.closeCount=0;window.fail=false;window.lost=false;
			const rows=[{id:1,flags:3,name:'現用'}];
			const request=async(op,body)=>{
				calls.push(op);buffers.push(body);
				if(op==='cancel')return new Uint8Array(0);
				if(op!=='prepare'||body.length!==11||new DataView(body.buffer).getUint32(0,true)!==7||body[8]!==195||body[10]!==42)throw Error('request');
				if(lost)throw Error('lost reservation');
				const out=new Uint8Array(152),v=new DataView(out.buffer);out.set([75,67,82,80,1,1,2,0]);v.setBigUint64(8,19n,true);v.setUint32(16,7,true);v.setUint32(20,3000,true);v.setUint32(24,4000,true);out.set([3,3,3,3],28);
				for(const [i,id,flags,name] of [[0,1,3,'現用'],[1,1,3,'現用'],[2,8,0,'<b>復元</b>']]){const off=32+40*i,b=new TextEncoder().encode(name);v.setUint32(off,id,true);out[off+4]=flags;out[off+5]=b.length;out.set(b,off+8);}return out;
			};
			const client=createHistoryRestoreClient(request,async()=>false);
			const cryptoAdapter={MAX_CIPHER:10,MAX_KEY:10,async prepareHistoryRestoreTransfer(opts){buffers.push(opts.cipher);if(opts.keyData)buffers.push(opts.keyData);if(fail||opts.entryId!==20||opts.passphrase!=='test only'||!opts.isCurrent(7,0)||opts.cipher[0]!==195||(opts.method==='key'&&opts.keyData[0]!==197))throw Error('fixture');return opts.encryptEntry(Uint8Array.of(1),7,0);}};
			window.ui=mountHistoryRestoreFromBackup(document.getElementById('restore'),client,7,rows,{cryptoAdapter,isCurrent:(r,d)=>r===7&&d===0,encryptEntry:async()=>{const b=Uint8Array.of(195,1,42);buffers.push(b);return b;}},()=>++closeCount);
		}''')

	def fill(self, method='passphrase'):
		p=self.page
		p.get_by_label('復号方法').select_option(method)
		p.get_by_label('バックアップファイル').set_input_files(dict(name='test.pgp',mimeType='application/octet-stream',buffer=b'\xc3\x01\x01'))
		if method=='key':
			p.get_by_label('秘密鍵ファイル',exact=True).set_input_files(dict(name='test.key',mimeType='application/octet-stream',buffer=b'\xc5\x01'))
		p.get_by_label('復号用パスフレーズ').fill('test only')
		p.get_by_label('復元元の世代ID').fill('20')
		p.get_by_label('復元先',exact=True).select_option('0')

	def test_key_file_and_cancel(self):
		p=self.page
		prepare=p.get_by_role('button',name='復元候補を取得')
		close=p.get_by_role('button',name='復元画面を終了')
		expect(prepare).to_be_disabled()
		expect(p.get_by_label('秘密鍵ファイル',exact=True)).to_be_disabled()
		self.fill('key')
		expect(prepare).to_be_enabled()
		prepare.click()
		expect(p.get_by_text('追加：履歴 #8 <b>復元</b>')).to_be_visible()
		expect(p.locator('#restore b')).to_have_count(0)
		expect(p.get_by_label('復号用パスフレーズ')).to_have_value('')
		expect(p.get_by_label('バックアップファイル')).to_have_value('')
		expect(close).to_be_disabled()
		p.get_by_role('button',name='予約を取消').click()
		expect(close).to_be_enabled()
		close.click()
		expect(p.locator('#restore')).to_be_empty()
		self.assertEqual(p.evaluate('calls'),['prepare','cancel'])
		self.assertTrue(p.evaluate('closeCount===1&&buffers.every(b=>b.every(x=>x===0))'))

	def test_wrong_input_before_reservation(self):
		p=self.page
		self.fill()
		prepare=p.get_by_role('button',name='復元候補を取得')
		p.get_by_label('復元元の世代ID').fill('0')
		expect(prepare).to_be_disabled()
		p.get_by_label('復元元の世代ID').fill('20')
		p.evaluate('fail=true')
		prepare.click()
		expect(p.get_by_role('status')).to_contain_text('準備に失敗')
		expect(p.get_by_label('復号用パスフレーズ')).to_be_enabled()
		self.assertEqual(p.evaluate('calls'),[])
		p.evaluate('fail=false')
		self.fill()
		prepare.click()
		expect(p.get_by_role('status')).to_contain_text('差分を確認')
		self.assertEqual(p.evaluate('calls'),['prepare'])

	def test_close_during_key_stream(self):
		p=self.page
		self.fill('key')
		# Native File inputs are used; keep only the key stream pending to model slow storage.
		p.evaluate("""()=>{
			const original=File.prototype.stream;
			window.keyReads=window.keyCancelled=0;window.keyChunk=Uint8Array.of(197);
			File.prototype.stream=function(){
				if(this.name!=='test.key')return original.call(this);
				return new ReadableStream({
					start(c){c.enqueue(keyChunk);++window.keyReads;},
					cancel(){++window.keyCancelled;}
				});
			};
		}""")
		p.get_by_role('button',name='復元候補を取得').click()
		p.wait_for_function('keyReads===1&&keyChunk[0]===0')
		p.evaluate('ui.clear()')
		expect(p.locator('#restore')).to_be_empty()
		p.wait_for_function('keyCancelled===1')
		self.assertEqual(p.evaluate('calls'),[])
		self.assertEqual(p.evaluate('buffers.length'),0)

	def test_unknown_reservation_requires_reconnect(self):
		p=self.page
		self.fill()
		p.evaluate('lost=true')
		p.get_by_role('button',name='復元候補を取得').click()
		expect(p.get_by_role('status')).to_contain_text('予約結果不明')
		expect(p.get_by_role('button',name='復元画面を終了')).to_be_disabled()
		expect(p.get_by_role('button',name='復元候補を取得')).to_be_disabled()
		p.evaluate('ui.clear()')
		expect(p.locator('#restore')).to_be_empty()
		self.assertEqual(p.evaluate('calls'),['prepare'])


if __name__=='__main__':
	unittest.main()
