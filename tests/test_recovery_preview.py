#!/usr/bin/env python3
# 復号・再暗号化を模擬し、実ブラウザで復旧画面の寿命と出力境界を検証する。
import os
from pathlib import Path
from playwright.sync_api import sync_playwright

ROOT=Path(__file__).resolve().parents[1]


def main():
	with sync_playwright() as playwright:
		browser=playwright.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
		page=browser.new_page()
		page.set_content('<main></main>')
		for name in ('kckm.js','backup_document.js','recovery_inventory.js','recovery_revocation.js','recovery_preview.js'):
			page.add_script_tag(path=str(ROOT/'configurator'/name))
		page.evaluate('''()=>{
			const root=document.querySelector('main');
			window.outputs=[];window.calls=[];window.mode='success';
			window.preview=createRecoveryPreview(root,async plain=>{
				window.input=plain;calls.push(Object.keys(RecoveryBackup.decode(plain).sections));
				if(mode==='delay'){await new Promise(resolve=>window.release=resolve);}
				if(mode==='error'){throw Error('secret error');}
				if(mode==='alias'){return plain;}
				if(mode==='oversize'){return new Uint8Array(3*1024*1024+1);}
				return window.cipher=new Uint8Array([1,2,3]);
			},cipher=>outputs.push(Array.from(cipher)));
			window.pack=value=>new TextEncoder().encode(JSON.stringify(value));
			const revision={id:1,name:'<img src=x onerror=alert(1)>',comment:'秘密情報',saved_at:'2026-12-03T00:00:00Z',protected:true,image:'S0NLTQEBAgAHAAAABAAAAAUAAAAZllLf'};
			const times=Object.fromEntries(['created_at','registered_at','first_seen_at','last_verified_at','replaced_at','deleted_at','last_used_at'].map(key=>[key,null]));
			const item={id:'0'.repeat(31)+'1',kind:'fido2-discoverable',device:'device',service:'Example',rp_id:'example.invalid',account:'<img src=x onerror=alert(1)>',comment:'台帳メモ',source:'device',presence:'present',pin_configured:null,recovery:'pending',times,display_label:'ラベル'};
			window.backup={version:1,sections:{keyboard:{version:1,active:1,next_id:2,items:[revision]},inventory:{version:3,items:[item],replacements:{}}}};
			window.openBackup=()=>{const data=pack(backup);preview.open(data);if(data.some(x=>x)){throw Error('plaintext retained');}};
			openBackup();
		}''')
		button=page.get_by_role('button',name='選択範囲を暗号化して出力')
		keyboard=page.get_by_label('キーマップ履歴')
		inventory=page.get_by_label('認証情報台帳')
		assert button.is_disabled()
		assert page.locator('img').count()==0
		assert '保護済み' in page.locator('main').inner_text()
		assert page.get_by_role('cell',name='Example / example.invalid').count()==1
		assert page.get_by_role('button',name='進捗変更').count()==0
		assert page.get_by_role('button',name='付加情報を更新').count()==0
		page.locator('summary').first.click()
		assert '台帳メモ' in page.locator('main').inner_text()
		inventory.check();button.click()
		assert page.evaluate('calls')==[['inventory']]
		assert page.evaluate('outputs')==[[1,2,3]]
		assert page.evaluate('input.every(x=>x===0)&&cipher.every(x=>x===0)')
		keyboard.check();button.click()
		assert page.evaluate('calls.at(-1)')==['keyboard','inventory']
		for mode in ('error','alias','oversize'):
			page.evaluate('m=>window.mode=m',mode);button.click()
			assert page.get_by_role('status').inner_text()=='暗号化出力を作成できませんでした。'
			assert page.evaluate('input.every(x=>x===0)&&outputs.length===2')
		page.evaluate("window.mode='delay'");button.click()
		assert button.is_disabled()
		page.get_by_role('button',name='閉じる').click()
		assert page.locator('main').inner_text()==''
		assert page.evaluate('input.every(x=>x===0)')
		page.evaluate('openBackup()');keyboard.check()
		assert button.is_disabled()
		page.evaluate('release()');page.wait_for_function('!document.querySelector("button:last-of-type").disabled')
		assert page.evaluate('outputs.length===2')
		page.evaluate("window.mode='success'");button.click()
		assert page.evaluate('outputs.length===3&&calls.at(-1)[0]==="keyboard"')
		page.evaluate('window.dispatchEvent(new Event("pagehide"))')
		assert page.locator('main').inner_text()==''
		page.evaluate('''()=>{const bad=pack({version:9});try{preview.open(bad);throw Error('accepted');}catch(e){if(e.message==='accepted'||bad.some(x=>x)){throw e;}}}''')
		assert page.locator('main').inner_text()==''
		page.evaluate('''()=>{preview.dispose();const data=pack(backup);try{preview.open(data);throw Error('accepted');}catch(e){if(e.message==='accepted'||data.some(x=>x)){throw e;}}}''')
		assert page.locator('main').inner_text()==''
		browser.close()
	print('Recovery preview PASS')


if __name__=='__main__':
	main()
