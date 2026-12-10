"""生成された単体HTMLをfile://で開き、実暗号処理とダウンロードを検証する。"""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile

from playwright.sync_api import sync_playwright, expect

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'scripts'), str(ROOT / 'tools'), str(ROOT / 'tests')]
from build_recovery_html import build
from selective_backup import export
from test_keymap_history import History, image, DATE
from test_credential_inventory import record


def main():
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('--browser-only', action='store_true', help='Exercise real Chromium/OpenPGP.js cryptography without GnuPG interoperability.')
	parser.add_argument('--require-windows', action='store_true', help='Reject Linux/WSL and other platforms before running the browser.')
	parser.add_argument('--report', type=Path, help='Write a new JSON report only if the selected test actually passes.')
	args = parser.parse_args()
	browser_only = args.browser_only
	system = platform.system()
	if args.require_windows and system != 'Windows':
		parser.error(f'Windows native Python required; detected {system}')
	if args.report and args.report.exists():
		parser.error('--report must name a new file')
	password = 'KeyCore-test-only-backup-password'
	key_password = 'KeyCore-test-only-private-password'
	with tempfile.TemporaryDirectory() as tmp:
		root = Path(tmp)
		html = root / 'KeyCore 復旧 テスト.html'
		html_bytes = build(Path(os.environ['KEYCORE_OPENPGP_PACKAGE']))
		html.write_bytes(html_bytes)
		home = root / 'gnupg'
		if not browser_only:
			home.mkdir(mode=0o700)
		def gpg(options, data):
			# 固定の試験用パスフレーズと架空データのみを使用する。
			result = subprocess.run(['gpg', '--no-options', '--homedir', str(home), '--batch', '--no-tty', '--pinentry-mode', 'loopback', '--no-symkey-cache', '--disable-dirmngr', '--no-auto-key-retrieve', *options], input=data, capture_output=True, check=False, timeout=60)
			if result.returncode:
				raise RuntimeError('GnuPG interoperability operation failed: ' + result.stderr.decode('utf-8', errors='replace').strip())
			return result.stdout
		try:
			with sync_playwright() as pw:
				options = {'executable_path': os.environ['KEYCORE_CHROMIUM']} if os.environ.get('KEYCORE_CHROMIUM') else {}
				browser = pw.chromium.launch(**options)
				browser_version = browser.version
				page = browser.new_page(accept_downloads=True, offline=True)
				requests = []
				page.on('request', lambda req: requests.append(req.url))
				# file://の禁止や非Secure Contextを成功扱いしない。
				page.goto(html.as_uri())
				assert page.evaluate('isSecureContext && !!crypto.subtle')
				expect(page.locator('#input')).to_be_enabled()
				inventory = dict(version=1, items=[record()])
				plain = export(['keyboard', 'inventory'], History(image(4), '試験', saved_at=DATE), inventory)
				if browser_only:
					cipher = bytes(page.evaluate('async ([plain, pass])=>Array.from(await RecoveryCrypto.encrypt(Uint8Array.from(plain),[],pass))', [list(plain), password]))
				else:
					cipher = gpg(['--passphrase', password, '--rfc4880', '--cipher-algo', 'AES256', '--compress-algo', 'none', '--output', '-', '--symmetric'], plain)
				def open_backup(data, method, pwd, key=None):
					page.locator('#method').select_option(method)
					page.locator('#backup').set_input_files(dict(name='test.pgp', mimeType='application/octet-stream', buffer=data))
					if key is not None:
						page.locator('#private').set_input_files(dict(name='key.asc', mimeType='application/pgp-keys', buffer=key))
					page.locator('#unlock').fill(pwd)
					page.locator('#decrypt').click()
				def download(selector):
					with page.expect_download(timeout=60000) as info:
						page.locator(selector).click()
					return Path(info.value.path()).read_bytes()
				open_backup(cipher, 'passphrase', 'wrong')
				expect(page.locator('#decrypt-status')).to_contain_text('失敗', timeout=60000)
				open_backup(cipher, 'passphrase', password)
				expect(page.locator('#output')).to_be_enabled(timeout=60000)
				page.locator('#key-name').fill('KeyCore file test')
				page.locator('#key-password').fill(key_password)
				page.locator('#key-password-confirm').fill(key_password)
				page.locator('#generate').click()
				expect(page.locator('#key-download a')).to_have_count(3, timeout=60000)
				public = download('#key-download a[download="keycore-public.asc"]')
				private = download('#key-download a[download="keycore-private-protected.asc"]')
				page.get_by_label('認証情報台帳').check()
				page.locator('#public').set_input_files(dict(name='public.asc', mimeType='application/pgp-keys', buffer=public))
				page.locator('#inspect').click()
				expect(page.locator('#fingerprints')).not_to_be_empty(timeout=60000)
				page.locator('#verified').check()
				page.locator('#new-password').fill(password)
				page.locator('#new-password-confirm').fill(password)
				page.locator('#ack').check()
				page.get_by_role('button', name='選択範囲を暗号化して出力').click()
				expect(page.locator('#download a')).to_have_count(1, timeout=60000)
				partial = download('#download a')
				if browser_only:
					recovered = bytes(page.evaluate('async ([cipher, pass])=>Array.from(await RecoveryCrypto.decrypt(Uint8Array.from(cipher),"passphrase",pass))', [list(partial), password]))
				else:
					recovered = gpg(['--passphrase', password, '--output', '-', '--decrypt'], partial)
				assert recovered == export(['inventory'], inventory=inventory)
				page.locator('#clear').click()
				open_backup(partial, 'key', key_password, private)
				expect(page.locator('#output')).to_be_enabled(timeout=60000)
				expect(page.get_by_label('キーマップ履歴')).to_have_count(0)
				page.locator('#clear').click()
				expect(page.locator('#preview')).to_be_empty()
				assert not any(url.startswith(('http:', 'https:', 'ws:', 'wss:')) for url in requests)
				browser.close()
		finally:
			if not browser_only:
				subprocess.run(['gpgconf', '--homedir', str(home), '--kill', 'all'], capture_output=True)
	mode = 'OpenPGP.js only; no GnuPG interoperability' if browser_only else 'GnuPG interoperability'
	if args.report:
		with args.report.open('x', encoding='utf-8') as output:
			json.dump({
				'schema': 1, 'result': 'PASS', 'utc': datetime.now(timezone.utc).isoformat(),
				'platform': system, 'browser': 'chromium', 'browser_version': browser_version,
				'html_sha256': hashlib.sha256(html_bytes).hexdigest(),
				'gpg_browser_interop': 'NOT_RUN' if browser_only else 'PASS',
				'scope': 'offline_file_url_only'
			}, output, indent=2)
			output.write('\n')
	print(f'Recovery file:// real cryptography PASS ({system}, {mode})')


if __name__ == '__main__':
	main()
