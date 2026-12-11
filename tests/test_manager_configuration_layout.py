#!/usr/bin/env python3
# 生成された設定画面を実DOMで検証する。HTTP操作は模擬し、実機の受入とは区別する。
import base64
import hashlib
import os
from pathlib import Path
import re
from playwright.sync_api import sync_playwright, expect

ROOT = Path(__file__).resolve().parents[1]


def main():
	generated = (ROOT/'keycore/include/keycore/manager_configuration_ui_generated.hpp').read_text(encoding='utf-8')
	style = re.search(r'<style>(.*?)</style>', generated, re.S).group(1)
	script = re.search(r'<script>(.*?)</script>', generated, re.S).group(1)
	digest = base64.b64encode(hashlib.sha256(style.encode()).digest()).decode()
	assert 'styleHash[]="'+digest+'"' in generated
	assert style == (ROOT/'configurator/manager-configuration.css').read_text(encoding='utf-8')
	with sync_playwright() as playwright:
		browser = playwright.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'), args=['--no-sandbox'])
		# CSPを適用した静的試験で、一致するCSSだけが有効になることを確認する。
		policy = browser.new_page()
		policy.set_content('<meta http-equiv="Content-Security-Policy" content="default-src \'none\'; style-src \'sha256-'+digest+'\'"><style>'+style+'</style><style>main{display:none}</style><main><div id="editor"></div></main>')
		assert policy.locator('main').is_visible()
		assert policy.locator('#editor').evaluate('e=>getComputedStyle(e).display') == 'grid'
		policy.close()
		page = browser.new_page(viewport={'width':375,'height':800})
		page.set_content('<style>'+style+'</style><meta name="keycore-csrf" content="0123456789abcdef0123456789abcdef"><main><h1>KeyCore Manager</h1><div id="editor"></div></main>')
		page.evaluate('''source=>{
			const location={protocol:'http:'};
			const fetch=async(path,request)=>{if(path!=='/api/v1/configuration'){throw Error('unexpected operation');}return new Response(window.fixture.slice(),{headers:{'Content-Type':'application/octet-stream','Content-Length':String(window.fixture.length)}});};
			new Function('globalThis','location','fetch',source+"\\nconst m={board:0x53533434,keys:44,layers:5,actions:Array.from({length:220},()=>[0,0,0,0])};m.actions[5]=[4,4,0,1];m.actions[49]=[5,0,0,0];window.fixture=configurationPack(2,m,encodeDance([{key:1,layer:0,term:180,taps:[[4,0,0,0]],hold:[0,0,0,0],multiHolds:[null,null]}],m),new Uint8Array(0));")({location},location,fetch);
		}''', script)
		page.get_by_role('button',name='現用設定を読み込む').click()
		page.get_by_role('status').wait_for()
		assert '現用RAM設定を取得' in page.get_by_role('status').inner_text()
		# 実際の File オブジェクトの stream() で選択ファイルを読み込む。
		group = page.get_by_role('navigation',name='設定区分')
		group.get_by_role('button',name='インポート',exact=True).click()
		file_input = page.locator('input[type=file]')
		read_file = page.get_by_role('button',name='KCHIを編集候補に読み込む')
		data = bytes(page.evaluate('Array.from(window.fixture)'))
		file_input.set_input_files(dict(name='ss44.kchi',mimeType='application/octet-stream',buffer=data))
		read_file.click()
		expect(page.get_by_role('status')).to_have_text('変更なし。')
		file_input.set_input_files(dict(name='broken.kchi',mimeType='application/octet-stream',buffer=b'X'+data[1:]))
		read_file.click()
		expect(page.get_by_role('status')).to_have_text('KCHIが不正です。')
		expect(page.get_by_role('button',name='変更を予約')).to_be_disabled()
		group.get_by_role('button',name='キーマップ',exact=True).click()
		# 共通ボード配置の44個のIDが一度ずつ表示され、選択操作は候補編集のみである。
		keys = page.locator('.key-layout [data-key-id]')
		assert keys.count() == 44
		ids = keys.evaluate_all('(bs)=>bs.map(b=>Number(b.dataset.keyId))')
		assert ids[:6] == [5,4,3,2,1,0] and ids[18:22] == [21,20,19,18] and ids[22:28] == [22,23,24,25,26,27] and ids[40:44] == [40,41,42,43]
		assert sorted(ids) == list(range(44))
		key5 = page.locator('[data-key-id="5"]')
		assert 'A / Alt' in key5.inner_text()
		key5.click()
		assert key5.get_attribute('aria-pressed') == 'true'
		assert page.get_by_label('Key ID',exact=True).input_value() == '5'
		assert page.get_by_label('HID Usage',exact=True).input_value() == '4'
		page.get_by_label('Layer ID',exact=True).select_option('1')
		assert 'B' in key5.inner_text() and key5.get_attribute('aria-pressed') == 'true'
		page.get_by_label('割当の種類',exact=True).select_option('modtap')
		page.get_by_label('キー名',exact=True).select_option('6')
		page.get_by_label('Alt',exact=True).check()
		page.get_by_role('button',name='キー割当を編集候補に反映').click()
		assert 'C / Alt' in key5.inner_text()
		assert page.get_by_label('Modifier mask',exact=True).input_value() == '4'
		page.get_by_label('割当の種類',exact=True).select_option('normal')
		page.get_by_label('Alt',exact=True).uncheck()
		page.get_by_role('button',name='キー割当を編集候補に反映').click()
		assert 'C' in key5.inner_text() and 'Alt' not in key5.inner_text()
		page.get_by_label('HID Usage',exact=True).fill('6')
		page.get_by_role('button',name='編集を反映',exact=True).click()
		assert 'C' in key5.inner_text()
		assert page.get_by_role('status').inner_text() == '編集済み（未適用）。'
		page.get_by_label('Key ID',exact=True).select_option('27')
		assert key5.get_attribute('aria-pressed') == 'false'
		assert page.locator('[data-key-id="27"]').get_attribute('aria-pressed') == 'true'
		nav = page.get_by_role('navigation',name='設定区分')
		assert nav.get_by_role('button',name='キーマップ').get_attribute('aria-pressed') == 'true'
		assert not page.get_by_label('判定時間 (ms)',exact=True).is_visible()
		nav.get_by_role('button',name='入力時間・拡張').click()
		assert not key5.is_visible()
		page.get_by_text('詳細設定 (KCIX JSON)',exact=True).click()
		page.get_by_label('Tap Hold判定時間 (ms)',exact=True).fill('440')
		nav.get_by_role('button',name='Tap Dance',exact=True).click()
		assert page.get_by_label('判定時間 (ms)',exact=True).is_visible()
		nav.get_by_role('button',name='入力時間・拡張').click()
		assert page.get_by_label('Tap Hold判定時間 (ms)',exact=True).input_value() == '440'
		nav.get_by_role('button',name='Tap Dance',exact=True).click()
		assert page.get_by_role('button',name='変更を予約').is_visible()
		assert page.get_by_role('button',name='Flash保存を予約').is_visible()
		assert '未適用' in page.locator('.manager-state').inner_text()
		page.get_by_label('判定時間 (ms)',exact=True).fill('350')
		page.get_by_role('button',name='Tap Dance時間を編集候補に反映').click()
		assert 'Tap Dance時間を編集済み' in page.get_by_role('status').inner_text()
		page.get_by_text('Tap Dance割当の新規登録・編集・削除',exact=True).click()
		page.get_by_label('Dance対象キー',exact=True).select_option('2')
		page.get_by_label('Dance対象レイヤー',exact=True).select_option('1')
		page.get_by_label('Tap回数',exact=True).select_option('2')
		page.get_by_label('Tap 1 キー名',exact=True).select_option('4')
		page.get_by_label('Tap 2 キー名',exact=True).select_option('5')
		page.get_by_label('Hold 2を指定',exact=True).check()
		page.get_by_label('Hold 2 Alt',exact=True).check()
		page.get_by_role('button',name='Tap Dance割当を編集候補に反映').click()
		assert 'Tap Dance割当を編集済み' in page.get_by_role('status').inner_text()
		assert page.get_by_label('対象割当',exact=True).locator('option[value="1:2"]').count() == 1
		page.get_by_role('button',name='選択したTap Dance割当を削除').click()
		assert page.get_by_label('対象割当',exact=True).locator('option[value="1:2"]').count() == 0
		# 長い設定差分や折り畳みを開いた状態でも画面外にはみ出さない。
		page.evaluate("document.querySelector('#editor ul').append(Object.assign(document.createElement('li'),{textContent:'A'.repeat(1024)}))")
		for scheme in ('light','dark'):
			page.emulate_media(color_scheme=scheme)
			for width in (320,375,768,1200):
				page.set_viewport_size({'width':width,'height':800})
				for section in ('キーマップ','入力時間・拡張','Tap Dance','インポート'):
					nav.get_by_role('button',name=section,exact=True).click()
					assert page.evaluate('document.documentElement.scrollWidth <= innerWidth'), (scheme,width,section,page.evaluate('document.documentElement.scrollWidth'))
					assert page.evaluate('''()=>Array.from(document.querySelectorAll('#editor button,#editor input,#editor textarea,#editor select')).filter(e=>e.getClientRects().length).every(e=>{const r=e.getBoundingClientRect();return r.left>=0&&r.right<=innerWidth;})'''), (scheme,width,section)
		# 明示破棄だけが編集候補を元に戻し、読込みを再度可能にする。
		read = page.get_by_role('button',name='現用設定を読み込む')
		discard = page.get_by_role('button',name='未適用の編集候補を破棄')
		assert read.is_disabled() and discard.is_visible() and discard.is_enabled()
		# 予約失敗時は候補を保持し、明示再照合後にだけ再予約可能とする。
		prepare = page.get_by_role('button',name='変更を予約')
		prepare.click()
		assert '予約失敗' in page.get_by_role('status').inner_text()
		assert prepare.is_disabled() and read.is_enabled() and discard.is_enabled()
		read.click()
		assert '候補を保持' in page.get_by_role('status').inner_text()
		expect(prepare).to_be_enabled()
		expect(read).to_be_disabled()
		discard.click()
		assert '本体設定は変更していません' in page.get_by_role('status').inner_text()
		assert read.is_enabled() and not discard.is_visible()
		nav.get_by_role('button',name='キーマップ').click()
		assert 'B' in key5.inner_text()
		nav.get_by_role('button',name='Tap Dance',exact=True).click()
		assert page.get_by_label('判定時間 (ms)',exact=True).input_value() == '180'
		page.keyboard.press('Tab')
		assert page.evaluate('document.activeElement.matches(":focus-visible")')
		browser.close()
	print('Manager configuration CSS/CSP/layout PASS')


if __name__ == '__main__':
	main()
