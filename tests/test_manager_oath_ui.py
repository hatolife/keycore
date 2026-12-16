"""生成OATH画面の実DOMと秘密の寿命を検査する。実機・外部通信は使用しない。"""
import os
import base64
import hashlib
from pathlib import Path
import re
import unittest

from playwright.sync_api import sync_playwright, expect

ROOT = Path(__file__).resolve().parents[1]
expect.set_options(timeout=2000)


class ManagerOathUiTest(unittest.TestCase):
	def test_generated_pages(self):
		with sync_playwright() as pw:
			browser = pw.chromium.launch(executable_path=(os.environ.get('KEYCORE_CHROMIUM') or ('/usr/bin/chromium' if Path('/usr/bin/chromium').is_file() else None)), args=['--no-sandbox'])
			for name in ('oath', 'full'):
				with self.subTest(page=name):
					page = browser.new_page()
					page.set_default_timeout(2000)
					try:
						self.check_page(page, name)
					finally:
						page.close()
			browser.close()

	def check_page(self, page, name):
		header = (ROOT/f'keycore/include/keycore/manager_{name}_ui_generated.hpp').read_text(encoding='utf-8')
		after = re.search(r'R"HTML\((.*?)\)HTML";', header, re.S).group(1)
		script = re.search(r'<script>(.*?)</script>', after, re.S).group(1)
		digest = base64.b64encode(hashlib.sha256(script.encode('utf-8')).digest()).decode('ascii')
		self.assertIn('hash[]="'+digest+'"', header)
		# HTTP配送はC++側の試験で確認する。同じCSPハッシュをmetaで適用する。
		html = '<!doctype html><html lang="ja"><head><meta charset="utf-8"><meta http-equiv="Content-Security-Policy" content="default-src \'none\'; script-src \'sha256-'+digest+'\'; connect-src \'none\'; base-uri \'none\'; form-action \'none\'"><meta name="keycore-csrf" content="'+'0'*32+after
		errors, requests = [], []
		page.on('pageerror', lambda error: errors.append(str(error)))
		page.on('request', lambda request: requests.append(request.url))
		page.set_content(html)
		expect(page.locator('#editor').get_by_role('button', name='ログイン', exact=True)).to_be_disabled()
		# 信頼済みHTTPSの代わりに明示的な模擬クライアントを接続する。通信を許可する変更はしない。
		page.evaluate('''()=>{
			const row={id:2n,issuer:'Test',account:'example',type:'hotp',algorithm:'SHA1',digits:6,exhausted:false};
			window.captured=null;window.returned=null;window.resume=null;window.invalidations=0;window.calls=[];
			window.mock={refresh:async()=>({generation:1,rows:[row]}),invalidate(){++invalidations;},wipeCode(){if(returned)returned.fill(0);},
				read:async(r,mode,p)=>{calls.push('read');captured=p;returned=Uint8Array.of(48,48,48,49,50,51);return {status:'code',mode,code:returned};},
				register:async()=>{calls.push('register');return {status:'saved'};}};
			window.ui=mountOathManager(document.getElementById('oath'),mock,{clipboard:null});
		}''')
		root = page.locator('#oath')
		button = lambda text: root.get_by_role('button', name=text, exact=True)
		seed = root.get_by_label('Base32またはotpauth URI', exact=True)
		password = root.get_by_label('操作別再認証用パスフレーズ', exact=True)
		confirm = root.get_by_label('登録内容を確認', exact=True)
		uri = 'otpauth://totp/Test:example?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ'
		button('一覧を取得').click()
		seed.fill(uri)
		button('登録候補を確認').click()
		confirm.check()
		expect(button('この内容を登録')).to_be_enabled()
		seed.fill('changed input')
		expect(seed).to_have_value('changed input')
		expect(button('この内容を登録')).to_be_disabled()
		expect(confirm).not_to_be_checked()
		seed.fill(uri)
		button('登録候補を確認').click()
		confirm.check()
		root.get_by_label('アカウント名', exact=True).fill('changed account')
		expect(button('この内容を登録')).to_be_disabled()
		password.fill('test-password')
		button('コード表示').click()
		expect(root.locator('pre')).to_have_text('000123')
		self.assertTrue(page.evaluate('captured.every(x=>!x)&&returned.every(x=>!x)'))
		button('一覧を取得').click()
		expect(root.locator('pre')).to_be_empty()
		page.evaluate('()=>{mock.read=async(r,mode,p)=>{captured=p;calls.push("read");return new Promise(resolve=>{resume=resolve;});};}')
		password.fill('test-password')
		button('コード表示').click()
		page.wait_for_function('resume!==null')
		self.assertTrue(page.evaluate('captured.some(x=>x)'))
		page.evaluate('ui.clear();if(captured.some(x=>x))throw Error("retained password");returned=Uint8Array.of(48,48,48,49,50,51);resume({status:"code",mode:"display",code:returned});')
		page.wait_for_function('returned.every(x=>!x)')
		expect(root).to_be_empty()
		self.assertEqual(page.evaluate('calls'), ['read', 'read'])
		self.assertEqual(page.evaluate('invalidations'), 1)
		self.assertEqual(errors, [])
		self.assertEqual(requests, [])


if __name__ == '__main__':
	unittest.main()
