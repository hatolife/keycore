"""Loopback-only Chromium test of the SS44 Basic Manager and simulated Flash."""
import argparse
from http.server import BaseHTTPRequestHandler, HTTPServer
import os
from pathlib import Path
import re
import subprocess
from threading import Lock, Thread

from playwright.sync_api import expect, sync_playwright


def exercise(executable):
    lock = Lock()

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, *_args):
            pass

        def forward(self):
            if not (self.path == '/history' or self.path.startswith('/api/v1/')):
                self.send_error(404)
                return
            original = {name: self.headers[name] for name in ('Host', 'Origin', 'Content-Type', 'Content-Length', 'X-KeyCore-CSRF') if self.headers[name] is not None}
            count = int(original.get('Content-Length', '0'))
            if not 0 <= count <= 4096:
                self.send_error(400)
                return
            head = (f'{self.command} {self.path} HTTP/1.1\r\n' +
                    ''.join(f'{k}: {v}\r\n' for k, v in original.items()) + '\r\n').encode('ascii')
            raw = head + self.rfile.read(count)
            with lock:
                result = transact(str(len(raw)).encode(), raw)
                try:
                    self.wfile.write(result)
                    self.wfile.flush()
                except OSError:
                    transact(b'discarded')
                    return
                transact(b'delivered')
            self.close_connection = True

        do_GET = forward
        do_POST = forward

    with HTTPServer(('127.0.0.1', 0), Handler) as server:
        host = f'127.0.0.1:{server.server_port}'
        origin = f'http://{host}'
        with subprocess.Popen([str(executable.resolve()), '--browser-fixture', host], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as fixture:
            def transact(command, data=b''):
                fixture.stdin.write(command + b'\n' + data)
                fixture.stdin.flush()
                size = fixture.stdout.readline()
                if not size:
                    raise RuntimeError('SS44 fixture closed unexpectedly')
                response = fixture.stdout.read(int(size))
                assert len(response) == int(size)
                return response

            def control(command):
                with lock:
                    return transact(command)

            thread = Thread(target=server.serve_forever, daemon=True)
            thread.start()
            try:
                with sync_playwright() as pw:
                    browser = pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM') or None)
                    context = browser.new_context()
                    context.route('**/*', lambda route: route.continue_() if route.request.url.startswith(origin + '/') else route.abort())
                    page = context.new_page()
                    button = lambda name: page.get_by_role('button', name=name, exact=True)
                    read = button('一覧を読込む')
                    reserve = button('操作を予約')
                    commit = button('物理承認後に確定')
                    result = button('結果確認')
                    action = page.locator('label').filter(has_text=re.compile(r'^操作 ')).locator('select')
                    target = page.locator('label').filter(has_text=re.compile(r'^対象 ')).locator('select')

                    def read_image():
                        return bytes(page.evaluate("""async () => {
                            const token = document.querySelector('meta[name=keycore-csrf]').content;
                            const response = await fetch('/api/v1/configuration', {
                                method:'POST', mode:'same-origin', credentials:'same-origin', redirect:'error',
                                headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':token},
                                body:new Uint8Array()
                            });
                            if (!response.ok) throw Error('Cannot read configuration: '+response.status);
                            return [...new Uint8Array(await response.arrayBuffer())];
                        }"""))

                    def refresh():
                        read.click()
                        expect(reserve).to_be_enabled(timeout=5000)

                    def prepare(kind):
                        action.select_option(str(kind))
                        reserve.click()
                        expect(commit).to_be_enabled(timeout=5000)

                    def save():
                        assert control(b'approve') == b'ok'
                        commit.click()
                        expect(result).to_be_enabled(timeout=5000)
                        result.click()
                        expect(page.get_by_text('保存完了。再読込み。', exact=True)).to_be_visible(timeout=5000)
                        refresh()

                    page.goto(origin + '/history')
                    expect(page.get_by_role('heading', name='本体履歴・プロファイル')).to_be_visible(timeout=5000)
                    refresh()
                    expect(action.locator('option[value="7"]')).to_have_count(1)
                    before = control(b'operations')
                    prepare(7)
                    commit.click()
                    expect(page.get_by_text('未完了・結果不明', exact=False)).to_be_visible(timeout=5000)
                    assert control(b'operations') == before
                    refresh()
                    prepare(7)
                    save()
                    expect(page.get_by_text('有効データ', exact=False)).to_be_visible()
                    action.select_option('2')
                    page.get_by_label('名称', exact=True).fill('Travel')
                    prepare(2)
                    save()
                    travel = target.locator('option').filter(has_text='Travel')
                    selected_id = travel.get_attribute('value')
                    assert selected_id is not None
                    target.select_option(selected_id)
                    prepare(3)
                    save()
                    expect(page.locator('li').filter(has_text='Travel [現用]')).to_have_count(1)
                    expected_image = read_image()
                    assert len(expected_image) == 3072 and expected_image[:5] == b'KCHI\x02'
                    previous = control(b'operations')
                    assert control(b'reboot') == b'ok'
                    page.reload()
                    refresh()
                    expect(page.locator('li').filter(has_text='Travel [現用]')).to_have_count(1)
                    assert read_image() == expected_image
                    assert control(b'operations') == previous
                    browser.close()
            finally:
                server.shutdown()
                thread.join(timeout=5)
                fixture.stdin.close()
                fixture.wait(timeout=5)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable', type=Path)
    exercise(parser.parse_args().executable)
    print('SS44 Chromium loopback history migration/profile/reboot PASS (simulated device)')


if __name__ == '__main__':
    main()
