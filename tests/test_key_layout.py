import os
import json
import unittest
from pathlib import Path
from playwright.sync_api import sync_playwright, expect

ROOT=Path(__file__).resolve().parents[1]
LAYOUT={'version':1,'board':7,'keys':3,'layers':2,'positions':[{'id':2,'x':0,'y':0,'w':1.5},{'id':0,'x':1.5,'y':0},{'id':1,'x':.25,'y':1}]}

class KeyLayoutTest(unittest.TestCase):
	def setUp(self):
		self.pw=sync_playwright().start()
		self.addCleanup(self.pw.stop)
		self.browser=self.pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
		self.addCleanup(self.browser.close)
		self.page=self.browser.new_page()
		self.page.set_content('''<input id="layout-file" type="file"><button id="layout-reset">reset</button><p id="layout-status"></p><label id="layout-control"><select id="layout-mode"><option value="physical">physical</option><option value="id">id</option></select></label><p id="layout-note"></p><div id="keys"></div>''')
		self.page.add_script_tag(content="const $=id=>document.getElementById(id);\n"+(ROOT/'configurator/key_layout.js').read_text()+"\nlet model={board:7,keys:3,layers:2,actions:[0,1,2,3,4,5]},selected=-1,layer=1,busy=false;function render(){renderKeyLayout(model,layer,selected,String,k=>{selected=k;render();},busy);}bindKeyLayoutImport(()=>model,render,()=>busy);$('layout-mode').onchange=render;render();")

	def load(self,data):
		self.page.locator('#layout-file').set_input_files({'name':'layout.json','mimeType':'application/json','buffer':json.dumps(data).encode()})

	def ids(self):
		return self.page.locator('#keys button').evaluate_all('(bs)=>bs.map(b=>Number(b.dataset.keyId))')

	def test_import_and_reset(self):
		p=self.page
		self.assertEqual(self.ids(),[0,1,2])
		self.load(LAYOUT)
		expect(p.locator('#layout-status')).to_contain_text('読み込みました')
		self.assertEqual(self.ids(),[2,0,1])
		b=p.locator('[data-key-id="2"]')
		self.assertEqual(b.evaluate('(e)=>e.style.gridColumn'),'1 / span 6')
		expect(b).to_have_text('2 · 5')
		b.click()
		p.locator('#layout-mode').select_option('id')
		self.assertEqual(self.ids(),[0,1,2])
		expect(b).to_have_attribute('aria-pressed','true')
		p.locator('#layout-mode').select_option('physical')
		self.assertEqual(self.ids(),[2,0,1])
		p.locator('#layout-reset').click()
		expect(p.locator('#layout-control')).to_be_hidden()
		self.assertEqual(self.ids(),[0,1,2])
		expect(b).to_have_attribute('aria-pressed','true')
		self.assertEqual(p.evaluate('model.actions'),list(range(6)))

	def test_invalid(self):
		p=self.page
		cases=[{**LAYOUT,'board':8},{**LAYOUT,'layers':1},{**LAYOUT,'keys':2},{**LAYOUT,'version':2},{**LAYOUT,'extra':1}]
		for change in [{'id':0},{'id':3},{'x':.1},{'x':-1},{'x':64},{'x':1},{'w':0},{'h':33},{'x':'0'},{'extra':1}]:
			cases.append({**LAYOUT,'positions':[{**LAYOUT['positions'][0],**change},*LAYOUT['positions'][1:]]})
		for data in cases:
			self.load(data)
			expect(p.locator('#layout-status')).to_contain_text('失敗')
			self.assertEqual(self.ids(),[0,1,2])
		self.load(LAYOUT)
		expect(p.locator('#layout-status')).to_contain_text('読み込みました')
		p.locator('#layout-file').set_input_files({'name':'huge.json','mimeType':'application/json','buffer':b' '*65537})
		expect(p.locator('#layout-status')).to_contain_text('64KiB')
		self.assertEqual(self.ids(),[0,1,2])

	def test_model_change_and_stale_read(self):
		p=self.page
		p.evaluate('''()=>{window.resolveLayout=null;File.prototype.text=function(){return new Promise(resolve=>{window.resolveLayout=resolve;});};}''')
		self.load(LAYOUT)
		p.wait_for_function('window.resolveLayout!==null')
		p.evaluate('''data=>{resetCustomKeyLayout();model={...model,board:8};render();window.resolveLayout(JSON.stringify(data));}''',LAYOUT)
		p.evaluate('''()=>new Promise(resolve=>setTimeout(resolve,0))''')
		expect(p.locator('#layout-control')).to_be_hidden()
		self.assertEqual(self.ids(),[0,1,2])
		self.assertEqual(p.locator('#layout-status').inner_text(),'')
		self.assertFalse(p.evaluate('customKeyLayout!==null'))

	def test_unknown_board_and_builtin(self):
		p=self.page
		p.evaluate('model={...model,board:null};resetCustomKeyLayout();render();')
		self.load(LAYOUT)
		expect(p.locator('#layout-status')).to_contain_text('失敗')
		p.evaluate('model={board:0x53533434,keys:44,layers:5,actions:Array(220).fill(0)};resetCustomKeyLayout();render();')
		self.assertEqual(self.ids()[:6],[5,4,3,2,1,0])
		self.assertEqual(sorted(self.ids()),list(range(44)))

	def test_fg16_coordinates(self):
		p=self.page
		for layers in (1,5):
			p.evaluate('l=>{model={board:0x46473136,keys:44,layers:l,actions:Array(44*l).fill(0)};layer=l-1;resetCustomKeyLayout();render();}',layers)
			expect(p.locator('#layout-note')).to_contain_text('SSS44')
			self.assertEqual(sorted(self.ids()),list(range(44)))
			grid=p.locator('#keys button').evaluate_all('(bs)=>Object.fromEntries(bs.map(b=>[b.dataset.keyId,[+b.style.gridColumnStart,+b.style.gridRowStart]]))')
			for i in range(22):
				r,c=divmod(i,6)
				x=(8 if r<3 else 7)+c
				y=4*r+([1,0,0,0,0,2] if r<3 else [2,1,0,0])[c]
				self.assertEqual(grid[str(i)],[(13-x)*4+1,y+1])
				self.assertEqual(grid[str(i+22)],[x*4+1,y+1])
		p.evaluate('model.layers=2;render();')
		expect(p.locator('#layout-control')).to_be_hidden()
		self.assertEqual(self.ids(),list(range(44)))

if __name__=='__main__':
	unittest.main()
