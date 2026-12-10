import base64
import hashlib
from html.parser import HTMLParser
import os
from pathlib import Path
import sys
from playwright.sync_api import sync_playwright, expect
import time

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'scripts'))
from build_recovery_html import build


class Document(HTMLParser):
	def __init__(self):
		super().__init__(convert_charrefs=True)
		self.csp=''
		self.scripts=[]
		self.style=[]
		self.mode=None

	def handle_starttag(self,tag,attrs):
		attrs=dict(attrs)
		if tag=='meta' and attrs.get('http-equiv')=='Content-Security-Policy':
			self.csp=attrs['content']
		if tag in ('script','style'):
			assert 'src' not in attrs
			self.mode=tag
			(self.scripts if tag=='script' else self.style).append('')

	def handle_endtag(self,tag):
		if tag==self.mode:
			self.mode=None

	def handle_data(self,data):
		if self.mode:
			(self.scripts if self.mode=='script' else self.style)[-1]+=data


def wait(page, expression):
	for _ in range(200):
		if page.evaluate(expression):
			return
		time.sleep(.05)
	raise AssertionError(expression)


def main():
	package=Path(os.environ['KEYCORE_OPENPGP_PACKAGE'])
	data=build(package)
	assert data==build(package)
	assert 'MIT License' in data.decode('utf-8') and 'GNU GENERAL PUBLIC LICENSE' in data.decode('utf-8')
	parsed=Document();parsed.feed(data.decode('utf-8'))
	assert len(parsed.scripts)==9 and len(parsed.style)==1
	# 入力拡張Codecも復旧文書の検証に必要なため、固定ソースと一致することを確認する。
	assert parsed.scripts[2]==(ROOT / 'configurator/kcix.js').read_text(encoding='utf-8')
	for script in parsed.scripts+parsed.style:
		assert "'sha256-"+base64.b64encode(hashlib.sha256(script.encode()).digest()).decode()+"'" in parsed.csp
	assert "connect-src 'none'" in parsed.csp and "'unsafe-inline'" not in parsed.csp and "'unsafe-eval'" not in parsed.csp
	with sync_playwright() as pw:
		browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
		page=browser.new_page();page.set_content(data.decode('utf-8'))
		assert page.locator('#input').evaluate("el=>el.disabled")
		assert page.locator('#keygen').evaluate("el=>el.disabled")
		# 非Secureな試験環境では製品暗号機能は無効。画面操作だけを模擬アダプターで試験する。
		page.evaluate('''()=>{
			window.testCalls=[];window.delay=false;window.delayEncrypt=false;
			const doc={version:1,sections:{inventory:{version:1,items:[]}}};
			bindRecoveryPage({MAX_CIPHER:100,MAX_KEY:100,
				decrypt:async(data,method,password,key)=>{testCalls.push([method,password,!!key]);if(delay){await new Promise(resolve=>window.release=resolve);}if(password==='wrong'){throw Error('wrong');}return new TextEncoder().encode(JSON.stringify(doc));},
				inspectPublic:async data=>({fingerprint:'A'.repeat(40),userIDs:['<img src=x onerror=alert(1)>']}),
				encrypt:async(plain,keys,pass)=>{testCalls.push([Object.keys(RecoveryBackup.decode(plain).sections),keys.length,pass]);if(delayEncrypt){await new Promise(resolve=>window.releaseEncrypt=resolve);}return new Uint8Array([1,2,3]);},
				generate:async(name,pass)=>({fingerprint:'B'.repeat(40),publicKey:'public',privateKey:'encrypted',revocationCertificate:'revocation'})});
		}''')
		def set_file(selector,name='test.pgp'):
			page.locator(selector).set_input_files(dict(name=name,mimeType='application/octet-stream',buffer=b'test-data'))
		def open_backup(password='test'):
			set_file('#backup');page.locator('#unlock').fill(password);page.locator('#decrypt').click()
		open_backup();wait(page,'!document.querySelector("#output").disabled')
		assert page.locator('#unlock').input_value()=='' and page.locator('#backup').input_value()==''
		page.get_by_label('認証情報台帳').check();page.locator('#ack').check()
		set_file('#public','public.asc');page.locator('#inspect').click();wait(page,'document.querySelector("#fingerprints").textContent.includes("AAAA")')
		assert page.locator('img').count()==0
		page.locator('#verified').check();page.locator('#new-password').fill('test-long-password');page.locator('#new-password-confirm').fill('test-long-password');page.locator('#ack').check()
		page.get_by_role('button',name='選択範囲を暗号化して出力').click();page.locator('#download a').wait_for()
		assert page.locator('#download a').get_attribute('href').startswith('blob:')
		assert page.evaluate('testCalls.at(-1)')==[['inventory'],1,'test-long-password']
		assert page.locator('#new-password').input_value()=='' and not page.locator('#ack').is_checked()
		page.evaluate('window.delayEncrypt=true');page.locator('#ack').check()
		page.get_by_role('button',name='選択範囲を暗号化して出力').click();wait(page,'typeof releaseEncrypt==="function"')
		page.get_by_label('認証情報台帳').uncheck();page.evaluate('releaseEncrypt()');wait(page,'!document.querySelector("#output").disabled')
		assert page.locator('#download a').count()==0 and not page.locator('#ack').is_checked()
		page.get_by_label('認証情報台帳').check()
		page.get_by_label('認証情報台帳').uncheck();assert page.locator('#download a').count()==0
		page.get_by_role('button',name='閉じる',exact=True).click();assert page.locator('#output').evaluate("el=>el.disabled") and page.locator('#preview').inner_text()==''
		open_backup('wrong');wait(page,'document.querySelector("#decrypt-status").textContent.includes("失敗")');assert page.locator('#output').evaluate("el=>el.disabled")
		page.evaluate('window.delay=true');open_backup();wait(page,'typeof release==="function"');page.locator('#clear').click();page.evaluate('release()');wait(page,'!document.querySelector("#input").disabled');assert page.locator('#preview').inner_text()=='' and page.locator('#output').evaluate("el=>el.disabled")
		page.locator('#key-name').fill('Test');page.locator('#key-password').fill('test-long-password');page.locator('#key-password-confirm').fill('test-long-password');page.locator('#generate').click();wait(page,'document.querySelectorAll("#key-download a").length===3');assert page.locator('#key-password').input_value()==''
		page.locator('#clear').click();assert page.locator('#key-download a').count()==0
		# 実File入力で低速・過長・途中終了を模擬し、復号や次のファイル読取りに進まないことを確認。
		page.evaluate("""()=>{
			const native=File.prototype.stream;
			window.fileReadNames=[];window.fileCancels=[];window.fileChunk=null;
			File.prototype.stream=function(){
				fileReadNames.push(this.name);
				if(!['slow.pgp','short.pgp','long.pgp','slow.asc'].includes(this.name)){return native.call(this);}
				const name=this.name, size=this.size;
				return new ReadableStream({
					start(c){window.fileChunk=new Uint8Array(name==='long.pgp'?size+1:1).fill(42);c.enqueue(fileChunk);if(name==='short.pgp')c.close();},
					cancel(){fileCancels.push(name);}
				});
			};
		}""")
		page.evaluate('window.delay=false;window.callsBeforeRead=testCalls.length')
		page.locator('#method').select_option('key')
		set_file('#backup','slow.pgp');set_file('#private','not-read.asc')
		page.locator('#unlock').fill('test');page.locator('#decrypt').click()
		wait(page,'fileChunk!==null && fileChunk[0]===0')
		page.locator('#clear').click()
		expect(page.locator('#input')).to_be_enabled()
		assert page.evaluate('fileReadNames')==['slow.pgp']
		assert page.evaluate('fileCancels')==['slow.pgp']
		assert page.evaluate('testCalls.length===callsBeforeRead')
		page.locator('#method').select_option('passphrase')
		for name in ['short.pgp','long.pgp']:
			set_file('#backup',name);page.locator('#unlock').fill('test');page.locator('#decrypt').click()
			expect(page.locator('#decrypt-status')).to_contain_text('失敗')
			expect(page.locator('#input')).to_be_enabled()
			assert page.evaluate('testCalls.length===callsBeforeRead && fileChunk.every(x=>x===0)')
		assert page.evaluate('fileCancels')==['slow.pgp','long.pgp']
		open_backup();expect(page.locator('#decrypt-status')).to_contain_text('完全性')
		page.evaluate('window.fileChunk=null')
		set_file('#public','slow.asc');page.locator('#inspect').click()
		wait(page,'fileChunk!==null && fileChunk[0]===0')
		page.locator('#clear').click()
		expect(page.locator('#input')).to_be_enabled()
		assert page.evaluate('fileCancels.at(-1)')=='slow.asc'
		expect(page.locator('#fingerprints')).to_be_empty()
		expect(page.locator('#download')).to_be_empty()

		# CSPで許可されていないインラインスクリプトは実行されない。
		assert page.evaluate('''()=>{const script=document.createElement('script');script.textContent='window.untrustedRan=true';document.body.append(script);return !window.untrustedRan;}''')
		browser.close()
	print('Recovery HTML / UI / CSP PASS (mock crypto UI)')


if __name__=='__main__':
	main()
