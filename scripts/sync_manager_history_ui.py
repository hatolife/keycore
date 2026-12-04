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
	# Basic専用ページ。ページ離脱・非表示時は明示再読込みまで履歴表示を破棄する。
	boot = """const historyRoot=document.getElementById('history');
const historyUi=mountHistoryManager(historyRoot,createHistoryManager(createHistoryHttpRequest(document.querySelector('meta[name=keycore-csrf]').content,'basic')));
function clearHistory(){historyUi.clear();}
window.addEventListener('pagehide',clearHistory);
document.addEventListener('visibilitychange',()=>{if(document.hidden)clearHistory();});
"""
	after = after.replace('</main>', '<div id="history"></div></main>').replace('</script>', client + boot + '</script>')
	script = after.split('<script>', 1)[1].split('</script>', 1)[0]
	digest = base64.b64encode(hashlib.sha256(script.encode('utf-8')).digest()).decode('ascii')
	return '#pragma once\n// scripts/sync_manager_history_ui.py で生成する。直接編集しない。\nnamespace keycore { namespace manager_history_ui_detail {\nstatic constexpr char after[]=R"HTML(' + after + ')HTML";\nstatic constexpr char hash[]="' + digest + '";\n}}\n'


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--check', action='store_true')
	args = parser.parse_args()
	root = Path(__file__).resolve().parents[1]
	path = root / 'keycore/include/keycore/manager_history_ui_generated.hpp'
	content = generate(root)
	if args.check:
		if not path.is_file() or path.read_bytes() != content.encode('utf-8'):
			parser.error('outdated Manager history UI')
	else:
		path.write_bytes(content.encode('utf-8'))


if __name__ == '__main__':
	main()
