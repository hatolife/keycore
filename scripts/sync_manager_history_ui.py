#!/usr/bin/env python3
"""既存ManagerのHTMLと履歴クライアントから配信データを同期する。"""
import argparse
import base64
import hashlib
from pathlib import Path
import re


def generate(root):
	base = (root / 'keycore/include/keycore/manager_http_ui.hpp').read_text(encoding='utf-8')
	match = re.search(r'static const char after\[\]=R"HTML\((.*?)\)HTML";', base, re.S)
	if not match:
		raise ValueError('base Manager HTML not found')
	after = match.group(1)
	if after.count('</main>') != 1 or after.count('<script>') != 1 or after.count('</script>') != 1:
		raise ValueError('unexpected base Manager HTML')
	client = (root / 'configurator/manager-history.js').read_text(encoding='utf-8')
	if '</script' in client.lower() or ')HTML"' in client:
		raise ValueError('unsafe script delimiter')
	# 単一HTTP交換を守るため、一覧取得全体とキーマップ取得を排他にする。
	for old, new in (
		("button.addEventListener('click',async()=>{", "let managerBusy=false,managerRetired=false;\nbutton.addEventListener('click',async()=>{\n if(managerBusy||managerRetired)return;\n managerBusy=true;"),
		("finally{clearTimeout(timer);button.disabled=false;}", "finally{clearTimeout(timer);managerBusy=false;button.disabled=managerRetired;if(managerRetired)status.textContent='';}"),
	):
		if after.count(old) != 1:
			raise ValueError('unexpected keymap handler')
		after = after.replace(old, new)
	# 履歴対応SS44ではKCKM単体ではなくKCHIの現用RAM画像を取得する。
	start = after.index("  const length=response.headers.get('Content-Length');")
	end = after.index(" }catch(e)", start)
	after = after[:start] + """  if(response.headers.get('Content-Length')!=='1952')throw Error('Invalid length');
  const image=new Uint8Array(await response.arrayBuffer());
  if(image.length!==1952||String.fromCharCode(...image.slice(0,4))!=='KCHI'||image[4]!==1||image.slice(5,8).some(Boolean))throw Error('Invalid KCHI');
  const view=new DataView(image.buffer),n=view.getUint32(12,true);
  if(view.getUint32(8,true)!==896||n<16||n>1040||(n-16)%32||image.slice(912+n).some(Boolean))throw Error('Invalid KCHI sizes');
  const check=(data,magic)=>{
   const v=new DataView(data.buffer,data.byteOffset,data.byteLength);
   if(String.fromCharCode(...data.slice(0,4))!==magic||data[4]!==1||data[5]!==5||v.getUint16(6,true)!==44||v.getUint32(8,true)!==0x53533434)throw Error('Invalid SS44 image');
   let crc=0xffffffff;
   for(let i=0;i<data.length-4;i++){crc^=data[i];for(let b=0;b<8;b++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}
   if((~crc>>>0)!==v.getUint32(data.length-4,true))throw Error('Invalid CRC');
  };
  check(image.subarray(16,912),'KCKM');check(image.subarray(912,912+n),'KCTD');
  status.textContent='SS44 / 5 layers / 44 keys / Tap Dance '+(n-16)/32+' (current RAM)';
""" + after[end:]
	after = after.replace("'/api/v1/keymap'", "'/api/v1/configuration'").replace('Read keymap', 'Read current configuration')
	# Basic専用ページ。離脱・非表示後は再接続するまで情報を表示しない。
	boot = """const historyRoot=document.getElementById('history');
const historyClient=createHistoryManager(createHistoryHttpRequest(document.querySelector('meta[name=keycore-csrf]').content,'basic'));
const historyUi=mountHistoryManager(historyRoot,{
 async refresh(){if(managerBusy||managerRetired)throw Error('Manager busy');managerBusy=true;button.disabled=true;try{return await historyClient.refresh();}finally{managerBusy=false;button.disabled=managerRetired;}},
 invalidate(){historyClient.invalidate();}
});
function clearHistory(){managerRetired=true;button.disabled=true;status.textContent='';historyUi.clear();}
if(location.pathname==='/history'){
 const back=document.createElement('button');back.textContent='設定編集に戻る';historyRoot.append(back);
 back.onclick=async()=>{
  if(managerBusy||managerRetired)return;
  managerBusy=true;back.disabled=true;button.disabled=true;
  const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),5000);
  try{
   const response=await fetch('/api/v1/ui-close',{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':document.querySelector('meta[name=keycore-csrf]').content},body:new Uint8Array(0),credentials:'same-origin',mode:'same-origin',cache:'no-store',redirect:'error',referrerPolicy:'same-origin',signal:controller.signal});
   if(managerRetired||controller.signal.aborted||response.status!==200||response.headers.get('Content-Type')!=='application/octet-stream'||response.headers.get('Content-Length')!=='0'||(await response.arrayBuffer()).byteLength||managerRetired||controller.signal.aborted)throw Error('Navigation failed');
   clearHistory();location.assign('/');
  }catch(e){if(!managerRetired)status.textContent='切替失敗。再入場してください。';}
  finally{clearTimeout(timer);managerBusy=false;back.disabled=button.disabled=managerRetired;}
 };
}
window.addEventListener('pagehide',clearHistory);
document.addEventListener('visibilitychange',()=>{if(document.hidden)clearHistory();});
"""
	after = after.replace('</main>', '<div id="history"></div></main>').replace('</script>', client + boot + '</script>')
	script = after.split('<script>', 1)[1].split('</script>', 1)[0]
	# 既存の固定応答枠内で配信するため、行コメントと先頭TABだけを除く。
	if '`' in script or any(line.rstrip('\r\n').endswith('\\') for line in script.splitlines(keepends=True)):
		raise ValueError('unsupported multiline JavaScript syntax')
	compact = ''.join(line.lstrip('\t') for line in script.splitlines(keepends=True) if not line.lstrip().startswith('//'))
	after = after.replace('<script>' + script + '</script>', '<script>' + compact + '</script>')
	script = compact
	digest = base64.b64encode(hashlib.sha256(script.encode('utf-8')).digest()).decode('ascii')
	return '#pragma once\n// scripts/sync_manager_history_ui.py で生成する。直接編集しない。\nnamespace keycore { namespace manager_history_ui_detail {\nstatic constexpr char after[]=R"HTML(' + after + ')HTML";\nstatic constexpr char hash[]="' + digest + '";\n}}\n'


def generate_edit(root):
	client = (root / 'configurator/manager-history.js').read_text(encoding='utf-8')
	client = client.split('// 履歴情報をテキストとして表示する。', 1)[0]
	editor = (root / 'configurator/manager-history-edit.js').read_text(encoding='utf-8')
	# 既存編集画面と同じKCHI検証を共用する。
	codec = ''.join((root / 'configurator' / name).read_text(encoding='utf-8') for name in ('kckm.js', 'kctd.js', 'kcix.js'))
	codec += (root / 'configurator/manager-configuration.js').read_text(encoding='utf-8').split('// 本体内の予約と物理承認', 1)[0]
	script = "'use strict';\n" + codec + client + editor + """const editor=mountHistoryEditor(document.getElementById('history'),document.querySelector('meta[name=keycore-csrf]').content);
window.addEventListener('pagehide',()=>editor.clear());
document.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});
"""
	if '</script' in script.lower() or ')HTML"' in script or '`' in script or any(line.rstrip('\r\n').endswith('\\') for line in script.splitlines(keepends=True)):
		raise ValueError('unsupported history editor script')
	script = ''.join(line.lstrip('\t') for line in script.splitlines(keepends=True) if not line.lstrip().startswith('//'))
	after = '\"><title>KeyCore History</title></head><body><main id="history"></main><script>' + script + '</script></body></html>'
	digest = base64.b64encode(hashlib.sha256(script.encode('utf-8')).digest()).decode('ascii')
	return '#pragma once\n// scripts/sync_manager_history_ui.py で生成する。直接編集しない。\nnamespace keycore { namespace manager_history_edit_ui_detail {\nstatic constexpr char after[]=R"HTML(' + after + ')HTML";\nstatic constexpr char hash[]="' + digest + '";\n}}\n'


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--check', action='store_true')
	args = parser.parse_args()
	root = Path(__file__).resolve().parents[1]
	for filename, content in (('manager_history_ui_generated.hpp', generate(root)), ('manager_history_edit_ui_generated.hpp', generate_edit(root))):
		path = root / 'keycore/include/keycore' / filename
		if args.check:
			if not path.is_file() or path.read_bytes() != content.encode('utf-8'):
				parser.error('outdated Manager history UI: ' + filename)
		else:
			path.write_bytes(content.encode('utf-8'))


if __name__ == '__main__':
	main()
