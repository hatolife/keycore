#!/usr/bin/env python3
"""Basic設定編集評価ページを共通CodecとJSから生成する。"""
import argparse
import base64
import hashlib
from pathlib import Path


def generate(root):
	script = "'use strict';\n" + ''.join((root / 'configurator' / name).read_text(encoding='utf-8') for name in ('kckm.js', 'kctd.js', 'manager-configuration.js'))
	script += "const editor=mountConfigurationEditor(document.getElementById('editor'),document.querySelector('meta[name=keycore-csrf]').content);\nwindow.addEventListener('pagehide',()=>editor.clear());\ndocument.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});\n"
	if '</script' in script.lower() or ')HTML"' in script:
		raise ValueError('unsafe script delimiter')
	after = '"><title>KeyCore Manager</title></head><body><main><h1>KeyCore Manager</h1><div id="editor"></div></main><script>' + script + '</script></body></html>'
	digest = base64.b64encode(hashlib.sha256(script.encode('utf-8')).digest()).decode('ascii')
	return '#pragma once\n// scripts/sync_manager_configuration_ui.py で生成する。直接編集しない。\nnamespace keycore { namespace manager_configuration_ui_detail {\nstatic constexpr char after[]=R"HTML(' + after + ')HTML";\nstatic constexpr char hash[]="' + digest + '";\n}}\n'


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--check', action='store_true')
	args = parser.parse_args()
	root = Path(__file__).resolve().parents[1]
	path = root / 'keycore/include/keycore/manager_configuration_ui_generated.hpp'
	content = generate(root).encode('utf-8')
	if args.check:
		if not path.is_file() or path.read_bytes() != content:
			parser.error('outdated Manager configuration UI')
	else:
		path.write_bytes(content)


if __name__ == '__main__':
	main()
