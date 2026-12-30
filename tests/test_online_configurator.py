import os
import struct
import unittest
import zlib
from pathlib import Path
from playwright.sync_api import sync_playwright, expect

MOCK = '''() => {
 const d={collections:[{usagePage:0xff44,usage:1,featureReports:[{reportId:0}]}],opened:false,productName:'Mock KeyCore',keys:2,layers:1,actions:[[4,0,0,0],[5,0,0,0]],allowed:true,idle:true,board:0x53533434,writes:0,corrupt:false,staged:null,commits:0,unsupported:false,loseCommit:false,failChunk:false,saveRequests:0,saveQueries:0,tokens:[],saveState:1,receipt:0,saveUnsupported:false,legacySave:false,loseSave:false,badReceipt:false,
 async open(){this.opened=true;},async close(){this.opened=false;},
 async sendFeatureReport(id,p){if(id!==0||p.length!==16)throw Error('bad report');this.p=p.slice();},
 async receiveFeatureReport(id){const r=this.p.slice(),op=r[1],k=r[6]*this.keys+r[4]+256*r[5];if(op===1){new DataView(r.buffer).setUint16(4,this.keys,true);r[8]=+this.allowed;r[9]=+this.idle;r[6]=this.layers;}else if(op===4){if(this.board===null)r[3]=3;else new DataView(r.buffer).setUint32(8,this.board,true);}else if(op===2){r.set(this.actions[k],8);}else if(op===3){this.writes++;if(!this.allowed)r[3]=4;else this.actions[k]=Array.from(r.slice(8,12));}if(op===9||op===10){const v=new DataView(r.buffer),token=v.getUint32(8,true);if(op===9)this.saveRequests++;else this.saveQueries++;if(this.saveUnsupported){r.fill(0,4);r[3]=3;}else if(op===10&&token!==this.receipt){r.fill(0,4);r[3]=8;}else if(op===9&&(token<this.receipt||(r[12]===1&&(token===this.receipt||this.legacySave)))){r.fill(0,4);r[3]=2;}else{if(op===9&&token!==this.receipt){this.tokens.push(token);this.receipt=token;this.saveState=1;if(this.loseSave)throw Error('lost save reply');}r[12]=this.saveState;if(this.badReceipt)r[8]^=1;}}else if(op>=5){r.fill(0,4);if(this.unsupported){r[3]=3;}else if(op===5){this.staged=[];}else if(op===6){if(this.failChunk){this.staged=null;r[3]=4;}else this.staged.push(...this.p.slice(8));}else if(op===7){this.actions=[this.staged.slice(12,16),this.staged.slice(16,20)];this.staged=null;this.commits++;if(this.loseCommit)throw Error('lost reply');}else if(op===8){this.staged=null;}else{r[3]=3;}}if(this.corrupt)r[2]^=1;const b=new Uint8Array(20);b.set(r,2);return new DataView(b.buffer,2,16);}};
 let listener;const h={async requestDevice(o){if(o.filters[0].usagePage!==0xff44)throw Error('bad filter');return [d];},addEventListener(n,f){listener=f;}};
 Object.defineProperty(navigator,'hid',{value:h});window.mock=d;window.unplug=()=>{d.opened=false;listener({device:d});};
}'''

class OnlineTest(unittest.TestCase):
	def setUp(self):
		self.pw=sync_playwright().start()
		self.addCleanup(self.pw.stop)
		self.browser=self.pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
		self.addCleanup(self.browser.close)
		self.page=self.browser.new_page(accept_downloads=True)
		self.page.evaluate(MOCK)
		self.page.set_content((Path(__file__).resolve().parents[1]/'configurator/online.html').read_text())
		self.page.locator('#connect').click()
		expect(self.page.locator('#status')).to_have_text('読み込み完了。')

	def test_edit_and_export(self):
		p=self.page
		p.locator('#keys button').first.click()
		p.locator('#usage').fill('7')
		p.locator('#write').click()
		expect(p.locator('#status')).to_contain_text('読み戻し成功')
		self.assertEqual(p.evaluate('mock.actions[0]'),[7,0,0,0])
		self.assertEqual(p.locator('#board').input_value(),'53533434')
		self.assertTrue(p.locator('#board').evaluate('e=>e.readOnly'))
		with p.expect_download() as dl:
			p.locator('#save').click()
		b=dl.value.path().read_bytes()
		self.assertEqual(b[:12],struct.pack('<4sBBHI',b'KCKM',1,1,2,0x53533434))
		self.assertEqual(b[12:-4],bytes([7,0,0,0,5,0,0,0]))
		self.assertEqual(zlib.crc32(b[:-4]),struct.unpack('<I',b[-4:])[0])

	def test_sss44_read_only(self):
		p=self.page
		p.evaluate('Object.assign(mock,{board:0x46473136,keys:44,layers:1,actions:Array(44).fill([5,0,0,0]),allowed:false}) && true')
		p.locator('#refresh').click()
		expect(p.locator('#fg16-guide')).to_contain_text('読取り専用')
		expect(p.locator('#keys button')).to_have_count(44)
		p.locator('#keys button').first.click()
		for name in ['write','applyBulk','flash-request','flash-confirm']:
			expect(p.locator('#'+name)).to_be_disabled()
		for name in ['ss44-guide','flash-panel','approval-status','ram-approval-panel']:
			expect(p.locator('#'+name)).to_be_hidden()
		expect(p.locator('#save')).to_be_enabled()
		self.assertEqual(p.evaluate('mock.writes+mock.saveRequests'),0)
		p.locator('#disconnect').click()
		expect(p.locator('#fg16-guide')).to_be_hidden()
		expect(p.locator('#flash-panel')).to_be_visible()

	def test_sss44_disconnect_unconfirmed(self):
		p=self.page
		p.evaluate('Object.assign(mock,{board:0x46473136,keys:44,layers:5,actions:Array(220).fill([5,0,0,0])}) && true')
		p.locator('#refresh').click()
		expect(p.locator('#fg16-guide')).to_contain_text('RAM編集版')
		p.locator('#disconnect').click()
		expect(p.locator('#status')).to_contain_text('ロックを確認できません')
		self.assertFalse(p.evaluate('mock.opened'))
		self.assertEqual(p.evaluate('mock.p[1]'),18)
		self.assertEqual(p.evaluate('mock.writes+mock.saveRequests'),0)

	def test_legacy(self):
		p=self.page
		p.evaluate('mock.board=null')
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		self.assertFalse(p.locator('#board').evaluate('e=>e.readOnly'))
		p.locator('#board').fill('1234')

	def test_denied_stale_and_disconnect(self):
		p=self.page
		p.locator('#keys button').first.click()
		p.evaluate('mock.allowed=false')
		p.locator('#write').click()
		expect(p.locator('#status')).to_contain_text('設定許可')
		self.assertEqual(p.evaluate('mock.writes'),0)
		p.evaluate('mock.allowed=true')
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		p.locator('#keys button').first.click()
		p.evaluate('mock.actions[0]=[9,0,0,0]')
		p.locator('#write').click()
		expect(p.locator('#status')).to_contain_text('設定が変化')
		self.assertEqual(p.evaluate('mock.writes'),0)
		p.evaluate('mock.corrupt=true')
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_contain_text('要求ID')
		p.evaluate('unplug()')
		expect(p.locator('#connect')).to_be_enabled()
		expect(p.locator('#panel')).to_be_hidden()

	def stage_bulk(self, board=0x53533434):
		data=struct.pack('<4sBBHI',b'KCKM',1,1,2,board)+bytes([7,0,0,0,8,0,0,0])
		data+=struct.pack('<I',zlib.crc32(data))
		self.page.locator('#bulkFile').set_input_files({'name':'test.kckm','mimeType':'application/octet-stream','buffer':data})

	def test_bulk_apply(self):
		p=self.page
		self.stage_bulk()
		expect(p.locator('#preview')).to_contain_text('2 / 2')
		self.assertEqual(p.evaluate('mock.commits'),0)
		p.locator('#applyBulk').click()
		expect(p.locator('#status')).to_contain_text('全キー読み戻し成功')
		self.assertEqual(p.evaluate('mock.actions'),[[7,0,0,0],[8,0,0,0]])
		self.assertEqual(p.evaluate('mock.commits'),1)

	def test_bulk_invalid_and_unsupported(self):
		p=self.page
		self.stage_bulk(7)
		expect(p.locator('#status')).to_contain_text('機種ID')
		expect(p.locator('#applyBulk')).to_be_disabled()
		self.stage_bulk()
		p.evaluate('mock.unsupported=true')
		p.locator('#applyBulk').click()
		expect(p.locator('#status')).to_contain_text('Status 3')
		self.assertEqual(p.evaluate('mock.writes+mock.commits'),0)

	def test_bulk_abort_and_unknown_commit(self):
		p=self.page
		self.stage_bulk()
		p.evaluate('mock.failChunk=true')
		p.locator('#applyBulk').click()
		expect(p.locator('#status')).to_contain_text('Status 4')
		self.assertEqual(p.evaluate('mock.commits'),0)
		p.evaluate('mock.failChunk=false;mock.loseCommit=true')
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		self.stage_bulk()
		p.locator('#applyBulk').click()
		expect(p.locator('#status')).to_contain_text('結果が不明')
		self.assertEqual(p.evaluate('mock.commits'),1)
		expect(p.locator('#panel')).to_be_hidden()

	def test_history_bulk_apply(self):
		p=self.page
		p.evaluate("""()=>{
		 const d=mock;d.keys=44;d.layers=5;d.actions=Array.from({length:220},()=>[4,0,0,0]);d.dance=encodeDance([],d);
		 const receive=d.receiveFeatureReport.bind(d);
		 d.receiveFeatureReport=async id=>{
		  const op=d.p[1];if(![11,12,20,30,31,32,33].includes(op))return receive(id);
		  const r=d.p.slice(),v=new DataView(r.buffer),off=v.getUint32(4,true),size=v.getUint32(8,true);r.fill(0,4);
		  if(op===20)r.set([1,3,3,0,0,1,10,48],4);
		  else if(op===11){v.setUint32(4,d.dance.length,true);v.setUint32(8,32,true);v.setUint32(12,d.board,true);}
		  else if(op===12){v.setUint32(4,off,true);r.set(d.dance.slice(off,off+8),8);}
		  else if(op===30){if(off!==d.board||size!==1952)throw Error('bad history begin');d.staged=[];}
		  else if(op===31){if(off!==d.staged.length)throw Error('bad history offset');d.staged.push(...d.p.slice(8));}
		  else if(op===32){if(d.staged.length!==1952)throw Error('bad history length');const b=Uint8Array.from(d.staged),w=new DataView(b.buffer),n=w.getUint32(8,true),m=w.getUint32(12,true);d.actions=Array.from({length:220},(_,i)=>Array.from(b.slice(28+i*4,32+i*4)));d.dance=b.slice(16+n,16+n+m);d.staged=null;d.commits++;}
		  else d.staged=null;
		  return new DataView(r.buffer);
		 };
		}""")
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		keys=struct.pack('<4sBBHI',b'KCKM',1,5,44,0x53533434)+bytes([9,0,0,0]+[4,0,0,0]*219)
		keys+=struct.pack('<I',zlib.crc32(keys))
		dance=struct.pack('<4sBBHI',b'KCTD',1,5,44,0x53533434)+struct.pack('<HBBBBH',22,0,0,1,0,175)+bytes([20,0,0,0]+[0]*8+[21,0,0,0]+[0]*8)
		dance+=struct.pack('<I',zlib.crc32(dance))
		data=(struct.pack('<4sB3xII',b'KCHI',1,len(keys),len(dance))+keys+dance).ljust(1952,b'\0')
		def stage(image):
			p.locator('#bulkFile').set_input_files({'name':'test.kchi','mimeType':'application/octet-stream','buffer':image})
		stage(data[:-1]+b'\1')
		expect(p.locator('#status')).to_contain_text('予約領域')
		expect(p.locator('#applyBulk')).to_be_disabled()
		stage(data)
		expect(p.locator('#preview')).to_contain_text('1 / 220')
		expect(p.locator('#preview')).to_contain_text('Tap Dance')
		self.assertEqual(p.evaluate('mock.commits+mock.writes+mock.saveRequests'),0)
		p.locator('#applyBulk').click()
		expect(p.locator('#status')).to_contain_text('KCHI一体RAM適用・KCKM/KCTD読み戻し成功')
		self.assertEqual(p.evaluate('mock.actions'),[[9,0,0,0]]+[[4,0,0,0]]*219)
		self.assertEqual(p.evaluate('Array.from(mock.dance)'),list(dance))
		self.assertEqual(p.evaluate('mock.commits'),1)
		self.assertEqual(p.evaluate('mock.saveRequests'),0)

	def test_ss44_layout_write(self):
		p=self.page
		p.evaluate('mock.keys=44;mock.layers=5;mock.actions=Array.from({length:220},()=>[4,0,0,0])')
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		keys=p.locator('#keys button')
		expect(keys).to_have_count(44)
		expect(keys.first).to_have_attribute('data-key-id','5')
		target=p.locator('[data-key-id="43"]')
		target.click()
		p.locator('#layer').select_option('4')
		p.locator('#layout-mode').select_option('id')
		expect(target).to_have_attribute('aria-pressed','true')
		self.assertEqual(keys.evaluate_all('(bs)=>bs.map(b=>Number(b.dataset.keyId))'),list(range(44)))
		p.locator('#layout-mode').select_option('physical')
		expect(target).to_have_attribute('aria-pressed','true')
		p.locator('#usage').fill('58')
		p.locator('#write').click()
		expect(p.locator('#status')).to_contain_text('読み戻し成功')
		self.assertEqual(p.evaluate('mock.actions'),[[4,0,0,0]]*219+[[58,0,0,0]])
		self.assertEqual(p.evaluate('mock.writes'),1)
		p.evaluate('mock.board=null')
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		expect(p.locator('#layout-control')).to_be_hidden()
		p.locator('#board').fill('53533434')
		expect(p.locator('#layout-control')).to_be_hidden()
		self.assertEqual(keys.evaluate_all('(bs)=>bs.map(b=>Number(b.dataset.keyId))'),list(range(44)))

	def request_flash(self):
		p=self.page
		p.locator('#flash-confirm').check()
		p.locator('#flash-request').click()

	def test_flash_success(self):
		p=self.page
		expect(p.locator('#flash-request')).to_be_disabled()
		self.request_flash()
		expect(p.locator('#flash-status')).to_contain_text('受け付けました')
		expect(p.locator('#flash-request')).to_be_disabled()
		expect(p.locator('#write')).to_be_disabled()
		p.locator('#flash-query').click()
		expect(p.locator('#flash-status')).to_contain_text('保存待ち')
		p.evaluate('mock.saveState=2')
		p.locator('#flash-query').click()
		expect(p.locator('#flash-status')).to_contain_text('保存済み')
		self.assertEqual(p.evaluate('mock.saveRequests'),1)
		self.assertEqual(p.evaluate('mock.saveQueries'),2)
		expect(p.locator('#flash-request')).to_be_disabled()
		self.request_flash()
		expect(p.locator('#flash-status')).to_contain_text('受け付けました')
		self.assertEqual(p.evaluate('mock.tokens'),[1,2])

	def test_flash_preflight_and_unsupported(self):
		p=self.page
		p.evaluate('mock.actions[0]=[9,0,0,0]')
		self.request_flash()
		expect(p.locator('#status')).to_contain_text('保存前')
		self.assertEqual(p.evaluate('mock.saveRequests'),0)
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		p.evaluate('mock.saveUnsupported=true')
		self.request_flash()
		expect(p.locator('#flash-status')).to_contain_text('未対応')
		self.assertEqual(p.evaluate('mock.saveRequests'),1)
		expect(p.locator('#flash-query')).to_be_disabled()
		p.evaluate('mock.board=null')
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		expect(p.locator('#flash-confirm')).to_be_disabled()

	def test_flash_lost_request(self):
		p=self.page
		p.evaluate('mock.loseSave=true')
		self.request_flash()
		expect(p.locator('#flash-status')).to_contain_text('結果が不明')
		expect(p.locator('#flash-request')).to_be_disabled()
		p.locator('#refresh').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		expect(p.locator('#flash-request')).to_be_disabled()
		expect(p.locator('#write')).to_be_disabled()
		p.locator('#disconnect').click()
		p.locator('#connect').click()
		expect(p.locator('#status')).to_have_text('読み込み完了。')
		expect(p.locator('#flash-confirm')).to_be_disabled()
		self.assertEqual(p.evaluate('mock.saveRequests'),1)

	def test_flash_bad_receipt(self):
		p=self.page
		self.request_flash()
		expect(p.locator('#flash-status')).to_contain_text('受け付けました')
		p.evaluate('mock.badReceipt=true')
		p.locator('#flash-query').click()
		expect(p.locator('#flash-status')).to_contain_text('結果が不明')
		expect(p.locator('#flash-query')).to_be_disabled()
		self.assertEqual(p.evaluate('mock.saveRequests'),1)

	def test_flash_disconnect(self):
		p=self.page
		self.request_flash()
		expect(p.locator('#flash-status')).to_contain_text('受け付けました')
		p.evaluate('unplug()')
		expect(p.locator('#flash-status')).to_contain_text('結果が不明')
		expect(p.locator('#flash-query')).to_be_disabled()
		self.assertEqual(p.evaluate('mock.saveQueries'),0)

	def stall(self, stage, op):
		p=self.page
		p.clock.install()
		p.evaluate("""([stage,op])=>{
		 const send=mock.sendFeatureReport.bind(mock),receive=mock.receiveFeatureReport.bind(mock);
		 window.sent=[];window.received=[];window.release=null;
		 mock.sendFeatureReport=async(id,packet)=>{sent.push(packet[1]);if(stage==='set'&&packet[1]===op)await new Promise(resolve=>{window.release=resolve;});return send(id,packet);};
		 mock.receiveFeatureReport=async(id)=>{const current=mock.p[1];received.push(current);if(stage==='get'&&current===op)await new Promise(resolve=>{window.release=resolve;});return receive(id);};
		}""",[stage,op])

	def expire_stall(self):
		p=self.page
		p.wait_for_function('window.release!==null')
		p.clock.fast_forward(5001)
		expect(p.locator('#status')).to_contain_text('タイムアウト')
		for selector in ['#connect','#disconnect','#refresh','#write','#applyBulk','#flash-request','#flash-query']:
			expect(p.locator(selector)).to_be_disabled()
		expect(p.locator('#panel')).to_be_hidden()

	def test_flash_set_timeout(self):
		p=self.page
		self.stall('set',9)
		self.request_flash()
		self.expire_stall()
		expect(p.locator('#flash-status')).to_contain_text('結果が不明')
		self.assertEqual(p.evaluate('sent.filter(x=>x===9)'),[9])
		p.evaluate('window.release()')
		p.clock.run_for(1)
		self.assertEqual(p.evaluate('received.filter(x=>x===9)'),[])
		p.evaluate('unplug()')
		expect(p.locator('#connect')).to_be_disabled()
		p.evaluate("$('connect').onclick();$('flash-request').onclick()")
		self.assertEqual(p.evaluate('sent.filter(x=>x===9)'),[9])

	def test_flash_get_timeout(self):
		p=self.page
		self.stall('get',9)
		self.request_flash()
		self.expire_stall()
		expect(p.locator('#flash-status')).to_contain_text('結果が不明')
		p.evaluate('window.release()')
		p.clock.run_for(1)
		self.assertEqual(p.evaluate('mock.saveRequests'),1)
		expect(p.locator('#flash-status')).to_contain_text('結果が不明')
		self.assertEqual(p.evaluate('sent.filter(x=>x===9||x===10)'),[9])

	def test_bulk_chunk_timeout_no_abort(self):
		p=self.page
		self.stall('get',6)
		self.stage_bulk()
		p.locator('#applyBulk').click()
		self.expire_stall()
		p.evaluate('window.release()')
		p.clock.run_for(1)
		self.assertEqual(p.evaluate('sent.filter(x=>x>=5&&x<=8)'),[5,6])
		self.assertEqual(p.evaluate('mock.commits'),0)

	def test_flash_query_timeout(self):
		p=self.page
		self.request_flash()
		expect(p.locator('#flash-status')).to_contain_text('受け付けました')
		self.stall('get',10)
		p.locator('#flash-query').click()
		self.expire_stall()
		p.evaluate('mock.saveState=2;window.release()')
		p.clock.run_for(1)
		expect(p.locator('#flash-status')).to_contain_text('結果が不明')
		self.assertEqual(p.evaluate('sent'),[10])

	def test_flash_receipt_collision(self):
		p=self.page
		p.evaluate('mock.receipt=1;mock.saveState=2')
		self.request_flash()
		expect(p.locator('#flash-status')).to_contain_text('衝突')
		self.assertEqual(p.evaluate('mock.saveRequests'),1)
		self.assertEqual(p.evaluate('mock.saveQueries'),0)
		self.assertEqual(p.evaluate('mock.tokens'),[])
		expect(p.locator('#write')).to_be_disabled()
		expect(p.locator('#flash-request')).to_be_disabled()

	def test_flash_legacy_strict_rejected(self):
		p=self.page
		p.evaluate('mock.legacySave=true')
		self.request_flash()
		expect(p.locator('#flash-status')).to_contain_text('未対応')
		self.assertEqual(p.evaluate('mock.saveRequests'),1)
		self.assertEqual(p.evaluate('mock.saveQueries'),0)
		self.assertEqual(p.evaluate('mock.tokens'),[])
		expect(p.locator('#flash-request')).to_be_disabled()

	def test_open_timeout(self):
		p=self.page
		p.locator('#disconnect').click()
		expect(p.locator('#connect')).to_be_enabled()
		p.clock.install()
		p.evaluate("()=>{mock.open=()=>new Promise(resolve=>{window.release=()=>{mock.opened=true;resolve();};});}")
		p.locator('#connect').click()
		self.expire_stall()
		p.evaluate('window.release()')
		p.clock.run_for(1)
		self.assertIsNone(p.evaluate('session'))
		expect(p.locator('#connect')).to_be_disabled()

	def test_close_timeout(self):
		p=self.page
		p.clock.install()
		p.evaluate("()=>{mock.close=()=>new Promise(resolve=>{window.release=()=>{mock.opened=false;resolve();};});}")
		p.locator('#disconnect').click()
		self.expire_stall()
		p.evaluate('window.release()')
		p.clock.run_for(1)
		expect(p.locator('#connect')).to_be_disabled()

	def test_disconnect_during_open(self):
		p=self.page
		p.locator('#disconnect').click()
		expect(p.locator('#connect')).to_be_enabled()
		p.evaluate("()=>{mock.open=()=>new Promise(resolve=>{window.release=()=>{mock.opened=true;resolve();};});}")
		p.locator('#connect').click()
		p.wait_for_function('window.release!==undefined')
		p.evaluate('unplug();window.release()')
		expect(p.locator('#status')).to_contain_text('接続開始中に切断')
		self.assertIsNone(p.evaluate('session'))
		expect(p.locator('#panel')).to_be_hidden()

	def test_late_completion_without_timer(self):
		p=self.page
		p.evaluate("""()=>{const start=performance.now.bind(performance),receive=mock.receiveFeatureReport.bind(mock);let late=0;Object.defineProperty(performance,'now',{value:()=>start()+late});mock.receiveFeatureReport=async id=>{const r=await receive(id);if(mock.p[1]===9)late=6000;return r;};}""")
		self.request_flash()
		expect(p.locator('#status')).to_contain_text('タイムアウト')
		expect(p.locator('#flash-status')).to_contain_text('結果が不明')
		expect(p.locator('#connect')).to_be_disabled()
		self.assertEqual(p.evaluate('mock.saveRequests'),1)

if __name__=='__main__':
	unittest.main()
