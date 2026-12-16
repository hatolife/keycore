"""Real Chromium Manager and C++ OATH service, with isolated synthetic records only."""
import os
from pathlib import Path
import subprocess
import sys

from playwright.sync_api import expect, sync_playwright

ROOT = Path(__file__).resolve().parents[1]
ORIGIN = 'https://keycore.invalid'
PASSWORD = 'synthetic-only'
CSRF = '0123456789abcdef0123456789abcdef'


def exercise(path):
    with subprocess.Popen([path, '--browser-service'], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as service:
        calls = []

        def intercept(route):
            request = route.request
            if request.url == ORIGIN + '/':
                return route.fulfill(content_type='text/html', body='<main></main>')
            assert request.url.startswith(ORIGIN + '/api/v1/') and request.method == 'POST'
            assert request.headers['x-keycore-csrf'] == CSRF
            op = request.url[len(ORIGIN):]
            payload = request.post_data_buffer or b''
            if op == '/api/v1/owner-authenticate':
                assert payload[4:] == PASSWORD.encode()
                payload = payload[:4]
            calls.append(op)
            service.stdin.write(f'{op} {len(payload)}\n'.encode() + payload)
            service.stdin.flush()
            n = int(service.stdout.readline(8))
            if n == -1:
                return route.fulfill(status=403, body=b'')
            assert 0 <= n <= 2048
            reply = service.stdout.read(n)
            assert len(reply) == n
            route.fulfill(headers={'Content-Type': 'application/octet-stream', 'Content-Length': str(n)}, body=reply)

        try:
            with sync_playwright() as playwright:
                browser = playwright.chromium.launch(executable_path=os.environ['KEYCORE_CHROMIUM'])
                page = browser.new_page()
                page.set_default_timeout(4000)
                page.route('**/*', intercept)
                page.goto(ORIGIN)
                for name in ('oath-import', 'oath-qr', 'manager-oath', 'manager-oath-ui'):
                    page.add_script_tag(path=str(ROOT / 'configurator' / (name + '.js')))
                page.evaluate('''csrf => {
                    const request = KeyCoreOathManager.createHttpRequest(csrf);
                    const client = KeyCoreOathManager.createClient(request, {wall:()=>80000});
                    window.fixtureUi=mountOathManager(document.querySelector('main'),client,{clipboard:null});
                }''', CSRF)
                button = lambda label: page.get_by_role('button', name=label, exact=True)
                status = page.get_by_role('status')
                password = page.get_by_label('操作別再認証用パスフレーズ', exact=True)
                entry = page.get_by_label('登録済み認証情報', exact=True)
                seed = page.get_by_label('Base32またはotpauth URI', exact=True)
                code = page.locator('pre')

                def refresh():
                    button('一覧を取得').click()
                    expect(status).to_contain_text('一覧取得完了')
                    expect(code).to_be_empty()

                def action(name, result):
                    password.fill(PASSWORD)
                    button(name).click()
                    expect(status).to_contain_text(result)
                    expect(password).to_have_value('')

                for kind, account in [('totp', 'time'), ('hotp', 'counter')]:
                    refresh()
                    suffix = '&counter=0' if kind == 'hotp' else ''
                    seed.fill('otpauth://' + kind + '/Example:' + account +
                              '?secret=GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ&issuer=Example' + suffix)
                    button('登録候補を確認').click()
                    page.get_by_label('登録内容を確認', exact=True).check()
                    action('この内容を登録', '操作完了')
                    expect(seed).to_have_value('')
                action('PC時刻を同期', '操作完了')
                # Public RFC 4226 fixture, with the TOTP clock fixed at step 2.
                for index, expected in [(0, '359152'), (1, '755224'), (1, '287082')]:
                    refresh()
                    entry.select_option(index=index)
                    action('コード表示', 'コード表示中')
                    expect(code).to_have_text(expected)
                refresh()
                assert calls.count('/api/v1/owner-authenticate') == 6
                assert calls.count('/api/v1/oath-commit') == 6
                page.evaluate('fixtureUi.clear()')
                expect(page.locator('main')).to_be_empty()
                browser.close()
            service.stdin.write(b'finish 0\n')
            service.stdin.flush()
            assert service.wait(timeout=10) == 0
        finally:
            if service.poll() is None:
                service.terminate()
    print('OATH Chromium → native registration, PC time and counter persistence PASS')


if __name__ == '__main__':
    exercise(sys.argv[1])
