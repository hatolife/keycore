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
	mode_group = parser.add_mutually_exclusive_group()
	mode_group.add_argument('--browser-only', action='store_true', help='Exercise real Chromium/OpenPGP.js cryptography without GnuPG interoperability.')
	mode_group.add_argument('--gpg-public-encrypt-only', action='store_true', help='Verify GnuPG public-key encryption into Chromium without an agent; not the full interoperability test.')
	parser.add_argument('--require-windows', action='store_true', help='Reject Linux/WSL and other platforms before running the browser.')
	parser.add_argument('--report', type=Path, help='Write a new JSON report only if the selected test actually passes.')
	args = parser.parse_args()
	full_gpg = not (args.browser_only or args.gpg_public_encrypt_only)
	public_gpg = args.gpg_public_encrypt_only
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
		if full_gpg or public_gpg:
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
				if not full_gpg:
					cipher = bytes(page.evaluate('async ([plain, pass])=>Array.from(await RecoveryCrypto.encrypt(Uint8Array.from(plain),[],pass))', [list(plain), password]))
				else:
					def gpg_encrypt(data, recipient=None):
						# 製品と同じ反復数を固定し、agentの校正値やキャッシュを使わない。
						extra = [] if recipient is None else ['--recipient-file', str(recipient), '--encrypt']
						return gpg(['--no-autostart', '--passphrase', password, '--rfc4880', '--s2k-cipher-algo', 'AES256',
									'--s2k-mode', '3', '--s2k-digest-algo', 'SHA256', '--s2k-count', '65011712',
									'--cipher-algo', 'AES256', '--compress-algo', 'none', '--output', '-', '--symmetric', *extra], data)
					cipher = gpg_encrypt(plain)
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
				if not full_gpg:
					recovered = bytes(page.evaluate('async ([cipher, pass])=>Array.from(await RecoveryCrypto.decrypt(Uint8Array.from(cipher),"passphrase",pass))', [list(partial), password]))
				else:
					recovered = gpg(['--no-autostart', '--passphrase', password, '--output', '-', '--decrypt'], partial)
				assert recovered == export(['inventory'], inventory=inventory)
				page.locator('#clear').click()
				open_backup(partial, 'key', key_password, private)
				expect(page.locator('#output')).to_be_enabled(timeout=60000)
				expect(page.get_by_label('キーマップ履歴')).to_have_count(0)
				page.locator('#clear').click()
				if full_gpg:
					# 製品書込み経路を使わず、GnuPGで暗号化したv4を復旧HTMLで個体別に確認する。
					device = 'kc1-' + '1' * 32
					item = dict(record(ident='2' * 32), display_label='試験', source='device', presence='present')
					doc = dict(version=1, sections=dict(inventory=dict(version=4, items=[item],
						replacements={}, device_ids={item['id']:device})))
					open_backup(gpg_encrypt(json.dumps(doc, ensure_ascii=False).encode()), 'passphrase', password)
					expect(page.locator('#output')).to_be_enabled(timeout=60000)
					page.get_by_text('盗難・紛失時の失効支援', exact=True).click()
					page.get_by_label('紛失機器の個体IDまたは表示名').select_option('id:' + device)
					expect(page.get_by_label('失効進捗 ' + item['id'])).to_have_value('pending')
					page.get_by_label('認証情報台帳', exact=True).check()
					page.locator('#new-password').fill(password)
					page.locator('#new-password-confirm').fill(password)
					page.locator('#ack').check()
					page.get_by_role('button', name='選択範囲を暗号化して出力').click()
					expect(page.locator('#download a')).to_have_count(1, timeout=60000)
					exported = download('#download a')
					assert json.loads(gpg(['--no-autostart', '--passphrase', password, '--output', '-', '--decrypt'], exported)) == doc
					page.locator('#clear').click()
				if full_gpg or public_gpg:
					# 一時領域の合成公開鍵だけをGnuPGへ渡す。秘密鍵をGnuPGへ渡さない。
					recipient = root / 'recipient.asc'
					recipient.write_bytes(public)
					incoming = gpg(['--no-autostart', '--recipient-file', str(recipient), '--rfc4880',
									'--cipher-algo', 'AES256', '--compress-algo', 'none', '--output', '-', '--encrypt'], plain)
					open_backup(incoming, 'key', key_password, private)
					expect(page.locator('#output')).to_be_enabled(timeout=60000)
					expect(page.get_by_label('キーマップ履歴')).to_have_count(1)
					expect(page.get_by_label('認証情報台帳')).to_have_count(1)
					decoded = bytes(page.evaluate(
						'async ([cipher, pass, key])=>Array.from(await RecoveryCrypto.decrypt(Uint8Array.from(cipher),"key",pass,Uint8Array.from(key)))',
						[list(incoming), key_password, list(private)]))
					assert decoded == plain
					page.locator('#clear').click()
				if full_gpg:
					# GnuPGからの公開鍵＋パスフレーズ併用。両経路とも同じ暗号文を独立に開ける。
					mixed = gpg_encrypt(plain, recipient)
					for method, secret, material in [('passphrase', password, None), ('key', key_password, private)]:
						open_backup(mixed, method, 'wrong', material)
						expect(page.locator('#decrypt-status')).to_contain_text('失敗', timeout=60000)
						expect(page.locator('#preview')).to_be_empty()
						open_backup(mixed, method, secret, material)
						expect(page.locator('#output')).to_be_enabled(timeout=60000)
						expect(page.get_by_label('キーマップ履歴')).to_have_count(1)
						expect(page.get_by_label('認証情報台帳')).to_have_count(1)
						decoded = bytes(page.evaluate(
							'async ([data, how, pass, key])=>Array.from(await RecoveryCrypto.decrypt(Uint8Array.from(data),how,pass,key && Uint8Array.from(key)))',
							[list(mixed), method, secret, list(material) if material else None]))
						assert decoded == plain
						page.locator('#clear').click()
				expect(page.locator('#preview')).to_be_empty()
				assert not any(url.startswith(('http:', 'https:', 'ws:', 'wss:')) for url in requests)
				browser.close()
		finally:
			if full_gpg:
				subprocess.run(['gpgconf', '--homedir', str(home), '--kill', 'all'], capture_output=True)
	if full_gpg:
		mode, gpg_result = 'GnuPG interoperability', 'PASS'
	elif public_gpg:
		mode, gpg_result = 'GnuPG public-key encrypt → Chromium only', 'PUBLIC_ENCRYPT_ONLY_PASS'
	else:
		mode, gpg_result = 'OpenPGP.js only; no GnuPG interoperability', 'NOT_RUN'
	if args.report:
		gpg_version = None
		if not args.browser_only:
			version = subprocess.run(['gpg', '--no-options', '--version'], capture_output=True, check=True, timeout=10)
			gpg_version = version.stdout.splitlines()[0].decode('ascii', errors='replace')
		with args.report.open('x', encoding='utf-8') as output:
			json.dump({
				'schema': 1, 'result': 'PASS', 'utc': datetime.now(timezone.utc).isoformat(),
				'platform': system, 'browser': 'chromium', 'browser_version': browser_version,
				'html_sha256': hashlib.sha256(html_bytes).hexdigest(),
				'gpg_browser_interop': gpg_result, 'gpg_version': gpg_version,
				'gpg_mixed_to_browser_both_methods': 'PASS' if full_gpg else 'NOT_RUN',
				'gpg_private_key_import': 'NOT_RUN',
				'scope': 'offline_file_url_only'
			}, output, indent=2)
			output.write('\n')
	print(f'Recovery file:// real cryptography PASS ({system}, {mode})')


if __name__ == '__main__':
	main()
