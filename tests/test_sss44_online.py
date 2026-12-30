"""0127。オフラインのChromiumで設定画面全体と模擬FG16の16 B Featureを接続する。"""
import json
import os
from pathlib import Path
import subprocess
import sys
import unittest

from playwright.sync_api import expect, sync_playwright

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from import_vial import convert

BRIDGE="""()=>{
 const device={
  collections:[{usagePage:0xff44,usage:1,featureReports:[{reportId:0}]}],
  productName:'FG16 test',opened:false,report:null,
  async open(){this.opened=true;},
  async close(){this.opened=false;},
  async sendFeatureReport(id,p){
   if(this.report||!this.opened||id||p.length!==16)throw Error('SET');
   this.report=await window.exchange(Array.from(p));
  },
  async receiveFeatureReport(id){
   if(!this.report||!this.opened||id)throw Error('GET');
   const r=this.report;this.report=null;return new DataView(new Uint8Array(r).buffer);
  }
 };
 Object.defineProperty(navigator,'hid',{value:{async requestDevice(){return [device];},addEventListener(){}}});
}"""
FG16=0x46473136
BINARY=None


@unittest.skipUnless(os.environ.get('KEYCORE_SSS44_RAM_TEST') or __name__=='__main__','SSS44 RAM host executable required')
class NativeOnline(unittest.TestCase):
	def test_edit(self):
		with subprocess.Popen([BINARY or os.environ['KEYCORE_SSS44_RAM_TEST'],'--webhid'],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as sim:
			try:
				self.configure(sim)
			finally:
				sim.stdin.close()
				self.assertEqual(sim.wait(timeout=10),0)

	def configure(self,sim):
		ops=[]
		def exchange(data):
			self.assertEqual(len(data),16)
			ops.append(data[1]);sim.stdin.write(bytes(data));sim.stdin.flush()
			result=sim.stdout.read(16)
			self.assertEqual(len(result),16)
			return list(result)

		with sync_playwright() as pw:
			browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM','/usr/bin/chromium'),args=['--no-sandbox'])
			p=browser.new_page(accept_downloads=True)
			p.context.set_offline(True)
			errors=[]
			p.on('pageerror',lambda e:errors.append(str(e)))
			p.expose_function('exchange',exchange)
			p.evaluate(BRIDGE)
			p.set_content((ROOT/'configurator/online.html').read_text())
			p.locator('#connect').click()
			expect(p.locator('#status')).to_have_text('読み込み完了。',timeout=30000)
			expect(p.locator('#fg16-guide')).to_contain_text('0と5')
			expect(p.locator('#flash-panel')).to_be_hidden()
			expect(p.locator('#flash-confirm')).to_be_disabled()
			expect(p.locator('#dance-panel')).to_be_visible()
			p.locator('#approval-status').click()
			for message in ['設定変更セッション有効','左物理キーID 0・5','左物理キーID 12・17','本体保存は非対応']:
				expect(p.locator('#approval-info')).to_contain_text(message)
			p.locator('#layer').select_option('4')
			p.locator('[data-key-id="43"]').click()
			p.locator('#usage').fill('87')
			p.locator('#flags').select_option('0')
			p.locator('#write').click()
			expect(p.locator('#status')).to_contain_text('読み戻し成功')
			with p.expect_download() as download:
				p.locator('#save').click()
			saved=download.value.path().read_bytes()
			self.assertEqual(len(saved),896)
			self.assertEqual(saved[8:12],FG16.to_bytes(4,'little'))
			self.assertEqual(saved[-8:-4],bytes([87,0,0,0]))

			# Vialの行優先、左右各4行。異なる機種の同寸法KCKMを拒否する。
			rows=[['KC_A']*6 for _ in range(8)]
			for i in (3,7): rows[i][4:]=[-1,-1]
			rows[3][0]='KC_B'
			rows[7][3]='KC_C'
			data={'version':1,'layout':[rows]*5}
			for board in (0x53533434,FG16):
				image,report=convert(data,board)
				self.assertEqual(report['keys'],44)
				p.locator('#bulkFile').set_input_files({'name':'from.vil.kckm','mimeType':'application/octet-stream','buffer':image})
				if board!=FG16:
					expect(p.locator('#status')).to_contain_text('機種ID')
					expect(p.locator('#applyBulk')).to_be_disabled()
					continue
				expect(p.locator('#preview')).to_contain_text('再起動')
				p.locator('#applyBulk').click()
				expect(p.locator('#status')).to_contain_text('全キー読み戻し成功',timeout=30000)
				with p.expect_download() as download:
					p.locator('#save').click()
				self.assertEqual(download.value.path().read_bytes(),image)
			dance=[dict(key=7,layer=0,term=200,taps=[[80,0,0,0],[81,0,0,0]],hold=[0,0,2,0],multiHolds=[None,None])]
			p.locator('#dance-json').fill(json.dumps(dance))
			p.locator('#dance-preview').click()
			p.locator('#dance-apply').click()
			expect(p.locator('#status')).to_contain_text('再起動で初期化',timeout=30000)
			self.assertEqual(json.loads(p.locator('#dance-json').input_value()),dance)
			p.locator('#approval-lock').click()
			expect(p.locator('#approval-info')).to_contain_text('ロックしました')
			p.locator('#refresh').click()
			expect(p.locator('#status')).to_contain_text('Basicを選択')
			expect(p.locator('#panel')).to_be_hidden()
			expect(p.locator('#approval-status')).to_be_enabled()
			p.locator('#disconnect').click()
			expect(p.locator('#fg16-guide')).to_be_hidden()
			self.assertFalse(errors)
			self.assertTrue({1,2,3,4,5,6,7,11,12,13,14,15,17,18,19}<=set(ops))
			self.assertFalse({9,10}&set(ops))
			self.assertEqual(ops.count(18),2)
			self.assertEqual(ops[-1],18)
			expect(p.locator('#status')).to_contain_text('ロックして切断')
			browser.close()


if __name__=='__main__':
	if len(sys.argv)>1: BINARY=sys.argv.pop(1)
	if not BINARY and not os.environ.get('KEYCORE_SSS44_RAM_TEST'):
		raise SystemExit('Usage: python3 tests/test_sss44_online.py path/to/keycore_sss44_ram_tests')
	unittest.main()
