#!/usr/bin/env python3
"""Basic設定編集評価ページを共通CodecとJSから生成する。"""
import argparse
import base64
import hashlib
from pathlib import Path


def generate(root):
	script = "'use strict';\n" + ''.join((root / 'configurator' / name).read_text(encoding='utf-8') for name in ('kckm.js', 'kctd.js', 'kcix.js', 'manager-configuration.js'))
	# SS44の共通座標だけを使用し、オフライン配置ファイル用UIは含めない。
	geometry = (root / 'configurator/key_layout.js').read_text(encoding='utf-8').split('function hasPhysicalLayout', 1)[0]
	script = script.replace("'use strict';\n", "'use strict';\n" + geometry, 1)
	script += "const editor=mountConfigurationEditor(document.getElementById('editor'),document.querySelector('meta[name=keycore-csrf]').content);\nwindow.addEventListener('pagehide',()=>editor.clear());\ndocument.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});\n"
	# 複数行文字列を許さず、行コメントと先頭TABだけを除く。
	if '`' in script or any(line.rstrip('\r\n').endswith('\\') for line in script.splitlines(keepends=True)):
		raise ValueError('unsupported multiline JavaScript syntax')
	script = ''.join(line.lstrip('\t') for line in script.splitlines(keepends=True) if not line.lstrip().startswith('//'))
	if '</script' in script.lower() or ')HTML"' in script:
		raise ValueError('unsafe script delimiter')
	style = (root / 'configurator/manager-configuration.css').read_text(encoding='utf-8')
	if '</style' in style.lower() or ')HTML"' in style:
		raise ValueError('unsafe style delimiter')
	after = '"><title>KeyCore Manager</title><style>' + style + '</style></head><body><main><h1>KeyCore Manager</h1><div id="editor"></div></main><script>' + script + '</script></body></html>'
	before = "<!doctype html><html lang=\"ja\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><meta name=\"keycore-csrf\" content=\""
	if len((before + '0' * 32 + after).encode('utf-8')) > 256*1024:
		raise ValueError('Manager HTML exceeds static page limit')
	digest = base64.b64encode(hashlib.sha256(script.encode('utf-8')).digest()).decode('ascii')
	style_hash = base64.b64encode(hashlib.sha256(style.encode('utf-8')).digest()).decode('ascii')
	return '#pragma once\n// scripts/sync_manager_configuration_ui.py で生成する。直接編集しない。\nnamespace keycore { namespace manager_configuration_ui_detail {\nstatic constexpr char after[]=R"HTML(' + after + ')HTML";\nstatic constexpr char hash[]="' + digest + '";\nstatic constexpr char styleHash[]="' + style_hash + '";\n}}\n'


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
