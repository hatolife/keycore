"""模擬通信で履歴読取りと表示をブラウザーで検証する。実機には接続しない。"""
import os
from pathlib import Path
from playwright.sync_api import sync_playwright, expect

SCRIPT = Path(__file__).resolve().parents[1] / 'configurator' / 'manager-history.js'
MOCK = '''() => {
	window.calls=[];window.mode='ok';window.resume=null;
	const request=async p=>{
		const r=new Uint8Array(16),v=new DataView(r.buffer),name=new TextEncoder().encode('<img src=x onerror=alert(1)>');
		calls.push(p[1]);r.set(p.slice(0,3));
		if(p[1]===20){r.set([3,3,3,0,1,1,10,48],4);v.setUint32(12,7,true);}
		else{v.setUint32(4,7,true);if(p[1]===21){v.setUint32(10,1,true);r[14]=3;r[15]=name.length;}
		else{const padded=new Uint8Array(32);padded.set(name);r.set(padded.slice(p[9]*8,p[9]*8+8),8);}}
		if(mode==='delay')await new Promise(r=>resume=r);
		if(mode==='denied')throw Error('denied');return r;
	};
	window.ui=mountHistoryManager(document.getElementById('root'),createHistoryManager(request));
}'''


def main():
	with sync_playwright() as playwright:
		browser = playwright.chromium.launch(executable_path=(os.environ.get('KEYCORE_CHROMIUM') or ('/usr/bin/chromium' if Path('/usr/bin/chromium').is_file() else None)), args=['--no-sandbox'])
		page = browser.new_page()
		page.set_content('<main id="root"></main>')
		page.add_script_tag(path=str(SCRIPT))
		page.evaluate(MOCK)
		root = page.locator('#root')
		button = root.get_by_role('button', name='履歴を読み込む')
		expect(root.get_by_role('status')).to_have_text('未取得')
		assert page.evaluate('calls.length') == 0
		button.click()
		expect(root.get_by_role('status')).to_contain_text('最小必要容量 40KiB')
		expect(root.locator('li')).to_have_text('プロファイル #1 <img src=x onerror=alert(1)> [現用]')
		assert root.locator('img').count() == 0
		assert page.evaluate('calls.length') == 7
		assert page.evaluate('calls') == [20, 21, 22, 22, 22, 22, 20]
		page.evaluate("mode='denied'")
		button.click()
		expect(root.get_by_role('status')).to_contain_text('失敗')
		assert root.locator('li').count() == 0
		page.evaluate("mode='delay'")
		button.click()
		page.wait_for_function('resume!==null')
		page.evaluate('ui.clear();resume()')
		expect(root).to_be_empty()
		assert page.evaluate('calls.length') == 9
		browser.close()
	print('Manager HTTP history browser PASS (mock API)')


if __name__ == '__main__':
	main()
