#!/usr/bin/env python3
"""Secure所有者認証ページと選択式OATHページを生成する。"""
import argparse
import base64
import hashlib
from pathlib import Path


def generate(root, oath=False, passkeys=False, inventory=False, change=False):
	names = ('manager-owner.js', 'oath-import.js', 'oath-qr.js', 'manager-oath.js', 'manager-oath-ui.js') if oath else ('manager-owner.js',)
	if change:
		names += ('manager-change.js',)
	if passkeys:
		names += ('manager-passkeys.js',)
	if inventory:
		names += ('backup_document.js', 'recovery_inventory.js', 'manager-inventory.js')
		if passkeys:
			names += ('manager-inventory-actions.js',)
	script = "'use strict';\n" + ''.join((root / 'configurator' / name).read_text(encoding='utf-8') for name in names)
	if inventory:
		script += "const csrf=document.querySelector('meta[name=keycore-csrf]').content,inventoryRoot=document.getElementById('inventory');\n"
		inventory_actions = ",mountInventoryActions" if passkeys else ""
		options = [f"openInventory:close=>mountInventoryPanel(inventoryRoot,csrf,close{inventory_actions})"]
		if passkeys:
			script += "const passkeyRoot=document.getElementById('passkeys');\n"
			options.append("openPasskeys:close=>mountPasskeyPanel(passkeyRoot,csrf,close)")
		if oath:
			script += "const oathRoot=document.getElementById('oath');\nlet oathPanel=null;\nfunction clearOath(){if(oathPanel){oathPanel.clear();oathPanel=null;}}\n"
			options += ["oathControls:true", "beforeOperation:clearOath", "vaultUnlocked:()=>{clearOath();oathPanel=mountOathManager(oathRoot,KeyCoreOathManager.createClient(KeyCoreOathManager.createHttpRequest(csrf)));}"]
		script += "const editor=mountOwner(document.getElementById('editor'),csrf,{" + ','.join(options) + "});\n"
	elif oath and passkeys:
		script += "const csrf=document.querySelector('meta[name=keycore-csrf]').content,oathRoot=document.getElementById('oath'),passkeyRoot=document.getElementById('passkeys');\nlet oathPanel=null;\nfunction clearOath(){if(oathPanel){oathPanel.clear();oathPanel=null;}}\nconst editor=mountOwner(document.getElementById('editor'),csrf,{oathControls:true,beforeOperation:clearOath,vaultUnlocked:()=>{clearOath();oathPanel=mountOathManager(oathRoot,KeyCoreOathManager.createClient(KeyCoreOathManager.createHttpRequest(csrf)));},openPasskeys:close=>mountPasskeyPanel(passkeyRoot,csrf,close)});\n"
	elif passkeys:
		script += "const csrf=document.querySelector('meta[name=keycore-csrf]').content,passkeyRoot=document.getElementById('passkeys');\nconst editor=mountOwner(document.getElementById('editor'),csrf,{openPasskeys:close=>mountPasskeyPanel(passkeyRoot,csrf,close)});\n"
	elif oath:
		script += "const csrf=document.querySelector('meta[name=keycore-csrf]').content,oathRoot=document.getElementById('oath');\nlet oathPanel=null;\nfunction clearOath(){if(oathPanel){oathPanel.clear();oathPanel=null;}}\nconst editor=mountOwner(document.getElementById('editor'),csrf,{oathControls:true,beforeOperation:clearOath,vaultUnlocked:()=>{clearOath();oathPanel=mountOathManager(oathRoot,KeyCoreOathManager.createClient(KeyCoreOathManager.createHttpRequest(csrf)));}});\n"
	elif change:
		script += "const editor=mountOwner(document.getElementById('editor'),document.querySelector('meta[name=keycore-csrf]').content,{enableChange:mountCredentialChange});\n"
	else:
		script += "const editor=mountOwner(document.getElementById('editor'),document.querySelector('meta[name=keycore-csrf]').content);\n"
	script += "window.addEventListener('pagehide',()=>editor.clear());\ndocument.addEventListener('visibilitychange',()=>{if(document.hidden)editor.clear();});\n"
	# 複数行文字列を許さず、行コメントと先頭TABだけを除く。
	# 台帳表示はテンプレート文字列を使うため、原文をそのまま埋め込む。
	if not inventory:
		if '`' in script or any(line.rstrip('\r\n').endswith('\\') for line in script.splitlines(keepends=True)):
			raise ValueError('unsupported multiline JavaScript syntax')
		script = ''.join(line.lstrip('\t') for line in script.splitlines(keepends=True) if not line.lstrip().startswith('//'))
	if '</script' in script.lower() or ')HTML"' in script:
		raise ValueError('unsafe script delimiter')
	oath_div = '<div id="oath"></div>' if oath else ''
	passkey_div = '<div id="passkeys"></div>' if passkeys else ''
	inventory_div = '<div id="inventory"></div>' if inventory else ''
	after = '"><title>KeyCore Secure Manager</title></head><body><main><h1>KeyCore Secure Manager</h1><div id="editor"></div>' + oath_div + passkey_div + inventory_div + '</main><script>' + script + '</script></body></html>'
	before = "<!doctype html><html lang=\"ja\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><meta name=\"keycore-csrf\" content=\""
	if len((before + '0' * 32 + after).encode('utf-8')) > 256*1024:
		raise ValueError('Manager HTML exceeds static page limit')
	digest = base64.b64encode(hashlib.sha256(script.encode('utf-8')).digest()).decode('ascii')
	namespace = ('manager_oath_passkey_ui_detail' if oath else 'manager_passkey_ui_detail') if passkeys else ('manager_oath_ui_detail' if oath else 'manager_owner_ui_detail')
	if change:
		namespace = 'manager_change_ui_detail'
	if inventory:
		namespace = 'manager_full_ui_detail' if oath and passkeys else 'manager_inventory_ui_detail'
	return '#pragma once\n// scripts/sync_manager_owner_ui.py で生成する。直接編集しない。\nnamespace keycore { namespace ' + namespace + ' {\nstatic constexpr char after[]=R"HTML(' + after + ')HTML";\nstatic constexpr char hash[]="' + digest + '";\n}}\n'


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--check', action='store_true')
	args = parser.parse_args()
	root = Path(__file__).resolve().parents[1]
	for oath, passkeys, inventory, name in ((False, False, False, 'manager_owner_ui_generated.hpp'), (True, False, False, 'manager_oath_ui_generated.hpp'), (False, True, False, 'manager_passkey_ui_generated.hpp'), (True, True, False, 'manager_oath_passkey_ui_generated.hpp'), (False, False, True, 'manager_inventory_ui_generated.hpp'), (True, True, True, 'manager_full_ui_generated.hpp'), (False, False, False, 'manager_change_ui_generated.hpp')):
		path = root / 'keycore/include/keycore' / name
		content = generate(root, oath, passkeys, inventory, name == 'manager_change_ui_generated.hpp').encode('utf-8')
		if args.check:
			if not path.is_file() or path.read_bytes() != content:
				parser.error('outdated Manager UI: ' + name)
		else:
			path.write_bytes(content)


if __name__ == '__main__':
	main()
