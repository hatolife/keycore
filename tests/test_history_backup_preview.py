#!/usr/bin/env python3
# 復旧画面で個別世代を選択し、選択変更後の遅延出力を破棄することを検証する。
import os
import base64
import json
from playwright.sync_api import sync_playwright
from test_history_backup_document import ROOT, fixture
from selective_backup import export_device_history


def main():
	_, whole, single = fixture()
	backup = json.loads(export_device_history('keyboard',whole))
	with sync_playwright() as playwright:
		browser=playwright.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
		page=browser.new_page()
		page.set_content('<main></main>')
		for name in ('kckm.js','backup_document.js','recovery_preview.js'):
			page.add_script_tag(path=str(ROOT/'configurator'/name))
		page.evaluate('''backup=>{
			window.outputs=[];window.calls=[];window.mode='success';
			window.preview=createRecoveryPreview(document.querySelector('main'),async plain=>{
				window.input=plain;const doc=RecoveryBackup.decode(plain);calls.push(JSON.parse(JSON.stringify(doc)));
				if(mode==='delay'){await new Promise(resolve=>window.release=resolve);}
				return window.cipher=new Uint8Array([1,2,3]);
			},cipher=>outputs.push(Array.from(cipher)));
			const plain=new TextEncoder().encode(JSON.stringify(backup));preview.open(plain);
			if(plain.some(x=>x)){throw Error('plaintext retained');}
		}''',backup)
		button=page.get_by_role('button',name='選択範囲を暗号化して出力')
		check=page.get_by_label('キーマップ履歴')
		scope=page.get_by_label('履歴の範囲')
		assert scope.is_disabled() and button.is_disabled()
		assert '確定改訂 22' in page.locator('main').inner_text()
		assert '現用🦜' in page.locator('main').inner_text() and '復帰必須' in page.locator('main').inner_text()
		check.check();scope.select_option('20');button.click()
		assert page.evaluate('Object.keys(calls[0].sections)')==['revision']
		assert page.evaluate('calls[0].sections.revision.image')==base64.b64encode(single).decode('ascii')
		assert page.evaluate('outputs.length===1&&input.every(x=>x===0)&&cipher.every(x=>x===0)')
		scope.select_option('');button.click()
		assert page.evaluate('calls[1]')==backup
		assert page.evaluate('outputs.length')==2
		page.evaluate("window.mode='delay'");scope.select_option('20');button.click()
		assert button.is_disabled()
		scope.select_option('10')
		assert page.evaluate('input.every(x=>x===0)')
		page.evaluate('release()');page.wait_for_function('!document.querySelector("button:last-of-type").disabled')
		assert page.evaluate('outputs.length===2&&cipher.every(x=>x===0)')
		page.evaluate("window.mode='success'");button.click()
		assert page.evaluate('outputs.length===3&&RecoveryBackup.deviceHistory(calls.at(-1).sections.revision,true).items[0].id===10')
		page.get_by_role('button',name='閉じる').click()
		assert page.locator('main').inner_text()==''
		browser.close()
	print('Device history recovery preview PASS')


if __name__=='__main__':
	main()
