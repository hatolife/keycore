"""パスキー管理UIの模擬試験。実機・ネットワークへ接続しない。"""
import os
from pathlib import Path
from playwright.sync_api import sync_playwright, expect

SCRIPT = Path(__file__).resolve().parents[1] / 'configurator' / 'manager-passkeys.js'
MOCK = '''() => {
	window.rows=[
		{index:0,rp:'a.invalid',service:'<img src=x onerror="window.injected=true">',account:'same',name:'表示名'},
		{index:1,rp:'b.invalid',service:'B',account:'same',name:'別の表示名'},
	];
	window.calls=[];window.result='deleted';window.delayed=false;window.resume=null;
	const catalog=()=>({existing:rows.length,remaining:8-rows.length,rows:rows.slice()});
	window.ui=mountPasskeyManager(document.getElementById('root'),{
		refresh:async()=>{calls.push('refresh');if(delayed)await new Promise(r=>resume=r);return catalog();},
		remove:async(row,confirmed)=>{
			calls.push(['remove',row.rp,confirmed]);
			if(result==='deleted'){rows.splice(rows.indexOf(row),1);return {status:'deleted',catalog:catalog()};}
			return {status:result,catalog:null};
		},
		invalidate:()=>calls.push('invalidate')
	});
}'''


def main():
	with sync_playwright() as playwright:
		browser = playwright.chromium.launch(executable_path=(os.environ.get('KEYCORE_CHROMIUM') or ('/usr/bin/chromium' if Path('/usr/bin/chromium').is_file() else None)), args=['--no-sandbox'])
		page = browser.new_page()
		page.set_content('<main id="root"></main>')
		page.add_script_tag(path=str(SCRIPT))
		page.evaluate(MOCK)
		root = page.locator('#root')
		expect(root.get_by_role('status')).to_have_text('未取得')
		assert page.evaluate('calls.length') == 0
		root.get_by_role('button', name='一覧を取得').click()
		expect(root.get_by_role('status')).to_have_text('登録済み 2 件 / 空き 6 件')
		assert root.locator('tbody tr').count() == 2
		assert root.locator('img').count() == 0
		assert not page.evaluate('Boolean(window.injected)')
		root.get_by_role('searchbox').fill('別の')
		assert root.locator('tbody tr').count() == 1
		expect(root.locator('tbody tr')).to_contain_text('b.invalid')
		root.get_by_role('searchbox').fill('')
		root.get_by_role('combobox').select_option('a.invalid')
		assert root.locator('tbody tr').count() == 1
		root.get_by_role('button', name='削除対象に選択').click()
		expect(root.get_by_role('button', name='この1件を削除')).to_be_disabled()
		expect(root).to_contain_text('削除は復元できません')
		expect(root).to_contain_text('登録先サービス側の登録情報は削除されません')
		root.get_by_role('button', name='取消').click()
		assert page.evaluate('calls') == ['refresh']
		root.get_by_role('button', name='削除対象に選択').click()
		root.get_by_role('checkbox').check()
		root.get_by_role('button', name='この1件を削除').click()
		expect(root.get_by_role('status')).to_have_text('削除完了。 登録済み 1 件 / 空き 7 件')
		expect(root.locator('tbody tr')).to_contain_text('b.invalid')
		assert page.evaluate('calls') == ['refresh', ['remove', 'a.invalid', True]]
		page.evaluate("window.result='unknown'")
		root.get_by_role('button', name='削除対象に選択').click()
		root.get_by_role('checkbox').check()
		root.get_by_role('button', name='この1件を削除').click()
		expect(root.get_by_role('status')).to_contain_text('削除結果不明')
		assert root.locator('tbody tr').count() == 0
		assert page.evaluate('calls') == ['refresh', ['remove', 'a.invalid', True], ['remove', 'b.invalid', True]]
		page.evaluate('window.delayed=true')
		root.get_by_role('button', name='一覧を取得').click()
		page.wait_for_function('window.resume!==null')
		page.evaluate('ui.clear();resume()')
		expect(root).to_be_empty()
		assert page.evaluate('calls.at(-1)') == 'invalidate'
		# 新規PIN認証画面は一覧を初期無効化し、PINを送信直後に消去する。
		page.evaluate("""() => {
			window.authOk=false;window.authCalls=0;window.timerCallback=null;
			const oldTimer=window.setTimeout;
			window.setTimeout=(fn,ms,...args)=>{if(ms===115000){timerCallback=fn;return 99999;}return oldTimer(fn,ms,...args);};
			window.ui=mountPasskeyManager(document.getElementById('root'),{
				authenticate:async pin=>{authCalls++;if(pin!=='12345678')throw Error('wrong fixture');return authOk;},
				refresh:async()=>({existing:1,remaining:7,rows:[{index:0,rp:'test.invalid',service:'',account:'',name:''}]}),
				remove:async()=>({status:'unknown',catalog:null}),invalidate:()=>{}
			});
		}""")
		pin = root.get_by_label('CTAP PIN', exact=True)
		refresh = root.get_by_role('button', name='一覧を取得')
		auth = root.get_by_role('button', name='CTAP PINで認証')
		expect(refresh).to_be_disabled()
		pin.fill('12345678')
		auth.click()
		expect(pin).to_have_value('')
		expect(root.get_by_role('status')).to_contain_text('CTAP認証に失敗')
		expect(refresh).to_be_disabled()
		page.evaluate('authOk=true')
		pin.fill('12345678')
		auth.click()
		expect(refresh).to_be_enabled()
		refresh.click()
		expect(root.locator('tbody tr')).to_contain_text('test.invalid')
		page.evaluate('timerCallback()')
		expect(refresh).to_be_disabled()
		expect(root.get_by_role('status')).to_contain_text('CTAP認証の期限切れ')
		assert root.locator('tbody tr').count() == 0
		assert page.evaluate('authCalls') == 2
		page.evaluate('ui.clear()')
		expect(root).to_be_empty()
		browser.close()
	print('manager passkey UI tests PASS')


if __name__ == '__main__':
	main()
