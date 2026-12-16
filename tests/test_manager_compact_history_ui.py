"""配信履歴編集JavaScriptの容量表示・削除選択を実ブラウザーのDOMで検証する。"""
import os
import base64
import hashlib
from pathlib import Path
import re
from playwright.sync_api import sync_playwright, expect

ROOT = Path(__file__).resolve().parents[1]
MOCK = '''
// 実機へ接続せず、HTTP境界に合成の通信応答を供給する。
window.calls=[];
const token='0123456789abcdef0123456789abcdef';
window.fetch=async (url,o)=>{
	if(o.headers['X-KeyCore-CSRF']!==token)throw Error('Invalid token');
	const body=o.body,operation=url.split('/').pop();calls.push([operation,Array.from(body)]);
	let response=new Uint8Array(16),v=new DataView(response.buffer);
	if(operation==='history-diagnostic'){
		if(body.length!==16)throw Error('Invalid request');
		response.set(body.slice(0,3));
		if(body[1]===20){response.set([5,3,3,2,1,1,10,48],4);v.setUint32(12,1,true);}
		else{
			v.setUint32(4,1,true);
			if(body[1]===21){response[8]=body[8];v.setUint32(10,body[8]+1,true);response[14]=[3,0,4][body[8]];}
			else if(body[1]===23){v.setUint32(8,6120,true);v.setUint32(12,20192,true);}
			else if(body[1]!==22)throw Error('Invalid operation');
		}
	}else if(operation==='history-prepare'){
		if(body.length!==48||body[4]!==6||body[5]!==1||body[6]!==1||body[7]!==1||new DataView(body.buffer).getUint32(8,true)!==2)throw Error('Invalid resize');
		response=Uint8Array.of(1,0,0,0,0,0,0,0);
	}else throw Error('Unexpected operation');
	return new Response(response,{status:200,headers:{'Content-Type':'application/octet-stream','Content-Length':String(response.length)}});
};
// about:blankで接続開始の検査だけを模擬する。実配信のオリジン・認証は検証対象外。
createHistoryHttpRequest=(csrf,mode)=>{
	if(csrf!==token||mode!=='basic')throw Error('Invalid context');
	return async packet=>new Uint8Array(await (await fetch('/api/v1/history-diagnostic',{headers:{'X-KeyCore-CSRF':csrf},body:packet})).arrayBuffer());
};
mountHistoryEditor(document.getElementById('history'),token);
'''


def main():
	generated = (ROOT / 'keycore/include/keycore/manager_history_edit_ui_generated.hpp').read_text(encoding='utf-8')
	script = re.search(r'<script>(.*?)</script>', generated, re.S).group(1)
	digest = base64.b64encode(hashlib.sha256(script.encode('utf-8')).digest()).decode('ascii')
	assert f'hash[]="{digest}"' in generated
	# 実配信スクリプトから末尾の起動だけを分離し、模擬通信を与える。
	code = script.split('const editor=mountHistoryEditor(document.getElementById(', 1)[0]
	assert code != script
	with sync_playwright() as pw:
		browser = pw.chromium.launch(executable_path=(os.environ.get('KEYCORE_CHROMIUM') or ('/usr/bin/chromium' if Path('/usr/bin/chromium').is_file() else None)), args=['--no-sandbox'])
		page = browser.new_page()
		page.set_default_timeout(3000)
		errors = []
		page.on('pageerror', lambda error: errors.append(str(error)))
		page.set_content('<main id="history"></main>')
		page.add_script_tag(content=code+MOCK)
		page.get_by_role('button', name='一覧を読込む').click()
		expect(page.get_by_text('空き 14072 B', exact=False)).to_be_visible()
		page.locator('label').filter(has_text=re.compile('^操作 ')).locator('select').select_option('6')
		page.locator('label').filter(has_text=re.compile('^履歴枠 ')).locator('input').fill('7')
		expect(page.get_by_text('全枠最大 18704 → 31152 B', exact=False)).to_be_visible()
		expect(page.get_by_text('満杯前に容量不足の可能性', exact=False)).to_be_visible()
		page.locator('label').filter(has_text=re.compile('^履歴枠 ')).locator('input').fill('1')
		page.locator('label').filter(has_text=re.compile('^プロファイル枠 ')).locator('input').fill('1')
		expect(page.get_by_text('削除対象：履歴 1件', exact=False)).to_be_visible()
		remove = page.locator('label').filter(has_text=re.compile('^縮小時削除（複数選択） ')).locator('select')
		assert remove.locator('option').count() == 1
		page.get_by_role('button', name='操作を予約', exact=True).click()
		assert page.evaluate("calls.every(x=>x[0]==='history-diagnostic')")
		remove.select_option('2')
		expect(page.get_by_text('6120 → 3008〜5144 / 20192 B', exact=False)).to_be_visible()
		expect(page.get_by_text('全枠最大 18704 → 6256 B', exact=False)).to_be_visible()
		page.get_by_role('button', name='操作を予約', exact=True).click()
		expect(page.get_by_text('予約済み。30秒以内', exact=False)).to_be_visible()
		assert page.evaluate("calls.at(-1)[0]") == 'history-prepare'
		assert not errors, errors
		browser.close()
	print('Manager compact history browser PASS (mock API, generated JS)')


if __name__ == '__main__':
	main()
