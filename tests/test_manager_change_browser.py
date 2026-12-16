"""Chromium owner rotation, in-process Mbed TLS and simulated SS44 matrix. Synthetic secrets only."""
import os
import re
import subprocess
import sys

from playwright.sync_api import expect, sync_playwright

ORIGIN = 'https://keycore.test'


def exercise(program, certificate, key):
    with subprocess.Popen([program, '--change-ui', certificate, key], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as server:
        calls = []
        errors = []

        def control(action):
            server.stdin.write(action.encode() + b'\n')
            server.stdin.flush()
            assert server.stdout.readline(8) == b'ok\n'

        def handle(route):
            req = route.request
            if req.method == 'GET' and req.url == ORIGIN + '/':
                raw = b'GET / HTTP/1.1\r\nHost: keycore.test\r\n\r\n'
            else:
                assert req.method == 'POST' and req.url.startswith(ORIGIN + '/api/v1/')
                path = req.url[len(ORIGIN):]
                assert re.fullmatch(r'/api/v1/[a-z-]+', path) and 'physical' not in path
                headers = req.all_headers()
                assert headers['origin'] == ORIGIN and headers['content-type'] == 'application/octet-stream'
                csrf = headers['x-keycore-csrf']
                assert re.fullmatch(r'[0-9a-f]{32}', csrf)
                data = req.post_data_buffer or b''
                calls.append(path.split('/')[-1])
                raw = (f'POST {path} HTTP/1.1\r\nHost: keycore.test\r\nOrigin: {ORIGIN}\r\n'
                       f'Content-Length: {len(data)}\r\nContent-Type: application/octet-stream\r\n'
                       f'X-KeyCore-CSRF: {csrf}\r\n\r\n').encode() + data
            server.stdin.write(f'request {len(raw)}\n'.encode() + raw)
            server.stdin.flush()
            length = int(server.stdout.readline(12))
            assert 0 < length < 128 * 1024
            response = server.stdout.read(length)
            lines, body = response.split(b'\r\n\r\n', 1)
            lines = lines.decode('ascii').split('\r\n')
            status = int(lines[0].split()[1])
            assert status == 200
            headers = {k.lower(): v.strip() for k, v in (line.split(':', 1) for line in lines[1:])}
            assert 'no-store' in headers['cache-control'] and int(headers['content-length']) == len(body)
            if req.method == 'GET':
                assert 'content-security-policy' in headers
            route.fulfill(status=status, headers=headers, body=body)

        with sync_playwright() as pw:
            options = {'executable_path': os.environ['KEYCORE_CHROMIUM']} if os.environ.get('KEYCORE_CHROMIUM') else {}
            browser = pw.chromium.launch(**options)
            try:
                page = browser.new_page(service_workers='block')
                page.set_default_timeout(25000)
                page.on('pageerror', lambda _: errors.append('error'))
                page.route('**/*', handle)
                page.goto(ORIGIN + '/')
                button = lambda name: page.get_by_role('button', name=name, exact=True)
                status = page.get_by_role('status')
                password, recovery = (page.locator('#editor > input').nth(i) for i in (0, 1))
                prepare = button('パスフレーズ変更の準備')
                expect(prepare).to_be_disabled()
                password.fill('test passphrase')
                button('ログイン').click()
                expect(prepare).to_be_enabled()
                prepare.click()
                begin = button('物理承認後に変更開始')
                expect(begin).to_be_enabled()
                prior = page.get_by_label('現在のパスフレーズ', exact=True)
                change = page.get_by_label('新しいパスフレーズ', exact=True)
                again = page.get_by_label('新しいパスフレーズ（確認）', exact=True)
                next_password = '架空の試験用パスフレーズ123'
                for bad in (True, False):
                    prior.fill('test passphrase')
                    change.fill(next_password)
                    again.fill('not matching' if bad else next_password)
                    if not bad:
                        control('approve')
                    begin.click()
                    if bad:
                        expect(status).to_contain_text('確認欄')
                        assert 'owner-change-begin' not in calls
                    else:
                        expect(status).to_contain_text('処理中')
                    assert page.locator('input').evaluate_all('inputs=>inputs.every(i=>!i.value)')
                button('保存結果確認').click()
                button('新復旧キー取得').click()
                expect(status).to_contain_text('確認欄へ再入力')
                token = page.locator('#editor > pre').inner_text()
                assert re.fullmatch(r'[0-9a-f]{64}', token)
                recovery.fill(token)
                button('復旧キーを再入力して確認').click()
                expect(status).to_contain_text('二度目')
                assert not page.locator('#editor > pre').inner_text()
                control('approve')
                button('二度目の物理承認後に確定').click()
                button('保存結果確認').click()
                expect(status).to_contain_text('変更完了')
                expect(prepare).to_be_disabled()
                password.fill(next_password)
                button('ログイン').click()
                expect(prepare).to_be_enabled()
                password.fill(next_password)
                button('保存庫解除').click()
                expect(status).to_contain_text('保存庫解除の応答')
                assert not errors and calls.count('owner-change-begin') == calls.count('owner-change-commit') == 1
                assert not any('recovery' in path for path in calls)
                control('finish')
                assert server.wait(timeout=15) == 0
            finally:
                browser.close()
    print('Owner change: Chromium / Mbed TLS / SS44 / replacement and relogin PASS')


if __name__ == '__main__':
    exercise(*sys.argv[1:])
