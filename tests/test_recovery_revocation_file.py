"""配布用HTMLをfile://で開き、失効進捗の実暗号保存・置換を確認する。"""
import json
import os
from pathlib import Path
import sys
import tempfile

from playwright.sync_api import expect, sync_playwright

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'scripts')]
from build_recovery_html import build
from test_recovery_inventory_ui import record


def main():
	# すべて架空データ。鍵・パスフレーズをネットワークへ送らない。
	password = 'KeyCore-local-test-progress-password'
	item_id = '1' * 32
	doc = {'version': 1, 'sections': {'inventory': {'version': 3, 'items': [record('1', 'lost')], 'replacements': {}}}}
	with tempfile.TemporaryDirectory() as temp, sync_playwright() as pw:
		html = Path(temp) / 'recovery.html'
		html.write_bytes(build(Path(os.environ['KEYCORE_OPENPGP_PACKAGE'])))
		opts = {'executable_path': os.environ['KEYCORE_CHROMIUM']} if os.environ.get('KEYCORE_CHROMIUM') else {}
		browser = pw.chromium.launch(**opts)
		try:
			context = browser.new_context(accept_downloads=True, offline=True)
			page = context.new_page()
			requests = []
			page.on('request', lambda req: requests.append(req.url))
			page.goto(html.as_uri())
			assert page.evaluate('isSecureContext && !!crypto.subtle')
			expect(page.locator('#input')).to_be_enabled()
			# 入口のバックアップも配布HTMLに含まれる実OpenPGP処理で作る。
			seed = bytes(page.evaluate(
				'async ([doc, pass])=>Array.from(await RecoveryCrypto.encrypt(new TextEncoder().encode(doc),[],pass))',
				[json.dumps(doc, ensure_ascii=False), password]))
			page.locator('#backup').set_input_files({'name': 'fixture.pgp', 'mimeType': 'application/octet-stream', 'buffer': seed})
			page.locator('#unlock').fill(password)
			page.locator('#decrypt').click()
			expect(page.locator('#decrypt-status')).to_contain_text('完全性', timeout=30_000)
			page.get_by_text('盗難・紛失時の失効支援', exact=True).click()
			page.get_by_label('紛失機器の表示名').select_option('lost')
			row = page.get_by_label('失効進捗 ' + item_id)
			apply_button = page.get_by_role('button', name='失効進捗を記録')
			hide_confirmed = page.get_by_label('失効確認済みを隠す')
			expect(hide_confirmed).not_to_be_checked()
			hide_confirmed.check()
			row.select_option('confirmed')
			page.get_by_label('対象登録と代替認証を確認し、サービス側の失効を確認した').check()
			apply_button.click()
			expect(hide_confirmed).to_be_focused()
			expect(row).to_have_count(0)
			expect(page.get_by_text('絞り込み対象はすべて失効確認済み（利用者申告）です。')).to_be_visible()
			secret = page.get_by_label('進捗ファイルのパスフレーズ')
			secret.fill(password)
			page.get_by_label('保存用パスフレーズの再入力').fill(password)
			page.get_by_role('button', name='進捗を暗号化して保存').click()
			link = page.get_by_role('link', name='keycore-revocation-progress.pgp')
			expect(link).to_be_visible(timeout=30_000)
			with page.expect_download() as entry:
				link.click()
			saved = Path(entry.value.path()).read_bytes()
			assert saved
			hide_confirmed.uncheck()
			expect(row).to_have_value('confirmed')
			row.select_option('deferred')
			apply_button.click()
			hide_confirmed.check()
			expect(row).to_have_value('deferred')

			progress_status = page.locator('fieldset p[aria-live="polite"]')

			def restore(passphrase, expected, message):
				page.get_by_label('暗号化進捗ファイル').set_input_files({'name': 'progress.pgp', 'mimeType': 'application/octet-stream', 'buffer': saved})
				secret.fill(passphrase)
				page.get_by_label('現在の台帳への進捗置換を確認した').check()
				button = page.get_by_role('button', name='進捗を復号して置換')
				button.click()
				expect(progress_status).to_have_text(message, timeout=30_000)
				expect(button).to_be_enabled()
				if expected is None:
					expect(row).to_have_count(0)
				else:
					expect(row).to_have_value(expected)
			restore('incorrect-passphrase', 'deferred', '進捗の暗号化または復元に失敗しました。')
			restore(password, None, '利用者申告の進捗を置き換えました。')
			hide_confirmed.uncheck()
			expect(row).to_have_value('confirmed')
			# 同名の別個体、改名、旧台帳由来の個体不明を実暗号化したv4文書から区別する。
			a, b = ('kc1-' + c * 32 for c in 'ab')
			items = [record(str(index), name) for index, name in enumerate(('同名', '同名', '変更後', '同名'), 1)]
			for item in items[:3]:
				item.update(source='device', presence='present')
			mapping = {item_id: a, '2' * 32: b, '3' * 32: a}
			v4 = dict(version=4, items=items, replacements={item_id:'2' * 32}, device_ids=mapping)
			doc = dict(version=1, sections=dict(inventory=v4))
			def open_v4():
				page.locator('#clear').click()
				encrypted = bytes(page.evaluate(
					'async ([doc, pass])=>Array.from(await RecoveryCrypto.offline.encrypt(new TextEncoder().encode(doc),[],pass))',
					[json.dumps(doc, ensure_ascii=False), password]))
				page.locator('#backup').set_input_files({'name': 'v4.pgp', 'mimeType': 'application/octet-stream', 'buffer': encrypted})
				page.locator('#unlock').fill(password)
				page.locator('#decrypt').click()
				expect(page.locator('#decrypt-status')).to_contain_text('完全性', timeout=30_000)
				page.get_by_text('盗難・紛失時の失効支援', exact=True).click()
				expect(page.get_by_text('個体IDは台帳上の記録', exact=False)).to_be_visible()
				expect(page.locator('#preview')).to_contain_text('新: 同名 / same')
				expect(page.get_by_label('失効進捗 ' + item_id)).to_have_count(0)
			open_v4()
			device = page.get_by_label('紛失機器の個体IDまたは表示名')
			device.select_option('id:' + a)
			expect(row).to_have_value('pending')
			expect(page.get_by_label('失効進捗 ' + '3' * 32)).to_have_count(1)
			expect(page.get_by_label('失効進捗 ' + '2' * 32)).to_have_count(0)
			expect(page.get_by_label('失効進捗 ' + '4' * 32)).to_have_count(0)
			# v3進捗を同じ記録IDだけで移行しない。
			restore(password, 'pending', '進捗の暗号化または復元に失敗しました。')
			row.select_option('checking')
			page.locator('tr').filter(has=row).get_by_role('button', name='失効進捗を記録').click()
			secret.fill(password)
			page.get_by_label('保存用パスフレーズの再入力').fill(password)
			page.get_by_role('button', name='進捗を暗号化して保存').click()
			expect(link).to_be_visible(timeout=30_000)
			with page.expect_download() as progress:
				link.click()
			saved = Path(progress.value.path()).read_bytes()
			assert saved and a.encode() not in saved
			# 選択出力も実際の暗号アダプターを通し、対応表・新旧関係を保持する。
			page.get_by_label('認証情報台帳', exact=True).check()
			page.locator('#new-password').fill(password)
			page.locator('#new-password-confirm').fill(password)
			page.locator('#ack').check()
			page.get_by_role('button', name='選択範囲を暗号化して出力').click()
			expect(page.locator('#download a')).to_be_visible(timeout=30_000)
			with page.expect_download() as out:
				page.locator('#download a').click()
			partial = Path(out.value.path()).read_bytes()
			recovered = page.evaluate(
				'async ([data, pass])=>JSON.parse(new TextDecoder().decode(await RecoveryCrypto.offline.decrypt(Uint8Array.from(data),"passphrase",pass)))',
				[list(partial), password])
			assert recovered == doc
			open_v4()
			device.select_option('id:' + a)
			restore(password, 'checking', '利用者申告の進捗を置き換えました。')
			device.select_option('id:' + b)
			expect(page.get_by_label('失効進捗 ' + '2' * 32)).to_have_value('pending')
			device.select_option('name:同名')
			expect(page.get_by_label('失効進捗 ' + '4' * 32)).to_have_value('pending')
			# 対応表だけが変わった文書にもKCRVを流用できない。
			mapping[item_id] = b
			open_v4()
			device.select_option('id:' + b)
			restore(password, 'pending', '進捗の暗号化または復元に失敗しました。')
			page.locator('#clear').click()
			expect(page.locator('#preview')).to_be_empty()
			expect(page.locator('#download')).to_be_empty()
			assert not any(u.startswith(('http:', 'https:', 'ws:', 'wss:')) for u in requests)
		finally:
			browser.close()
	print('Recovery file:// real OpenPGP v3/v4 revocation progress PASS')


if __name__ == '__main__':
	main()
