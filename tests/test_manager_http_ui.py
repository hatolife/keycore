"""本体生成HTMLをブラウザーで試験する。通信は模擬し、実機を操作しない。"""
import base64
import hashlib
import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path

from playwright.sync_api import sync_playwright, expect

TOKEN = '0123456789abcdef0123456789abcdef'
MOCK = '''image => {
 window.mock={mode:'valid',posts:[]};
 window.fetch=async (url,options)=>{
  mock.posts.push([url,options.method,options.headers['X-KeyCore-CSRF'],options.headers['Content-Type'],options.body.length,options.redirect,options.cache]);
  if(mock.mode==='timeout')return new Promise((resolve,reject)=>options.signal.addEventListener('abort',()=>reject(Error('timeout'))));
  if(mock.mode==='redirect')throw Error('redirect');
  let data=new Uint8Array(image);
  if(mock.mode==='crc')data[data.length-1]^=1;
  if(mock.mode==='oversize')data=new Uint8Array(16385);
  return new Response(data,{status:mock.mode==='denied'?403:200,headers:{'Content-Type':'application/octet-stream','Content-Length':String(data.length)}});
 };
}'''


def main():
	response = subprocess.check_output([str(Path(sys.argv[1]).resolve()), '--response'])
	headers, body = response.split(b'\r\n\r\n', 1)
	script = re.search(rb'<script>(.*?)</script>', body, re.S).group(1)
	assert b'sha256-' + base64.b64encode(hashlib.sha256(script).digest()) in headers
	csp = re.search(rb'Content-Security-Policy: (.*?)\r\n', headers).group(1).decode()
	# ヘッダー配送は別途検証し、ここでは同じスクリプトハッシュをmeta CSPで適用する。
	csp = csp.replace("; frame-ancestors 'none'", '')
	html = body.decode().replace('<head>', '<head><meta http-equiv="Content-Security-Policy" content="' + csp + '">', 1)
	image = struct.pack('<4sBBHI4s', b'KCKM', 1, 1, 1, 7, b'\x04\x00\x00\x00')
	image += struct.pack('<I', zlib.crc32(image))
	with sync_playwright() as playwright:
		browser = playwright.chromium.launch(executable_path='/usr/bin/chromium' if Path('/usr/bin/chromium').is_file() else None, args=['--no-sandbox'])
		page = browser.new_page()
		page.evaluate(MOCK, list(image))
		page.set_content(html)
		expect(page.locator('#status')).to_have_text('Not read')
		assert page.evaluate('mock.posts.length') == 0
		for index, mode in enumerate(('valid', 'crc', 'oversize', 'denied', 'redirect', 'timeout', 'valid')):
			page.evaluate('mode=>mock.mode=mode', mode)
			page.get_by_role('button', name='Read keymap').click()
			expected = 'Board 00000007 / 1 layers / 1 keys' if mode == 'valid' else 'Read failed. Reconnect or retry manually.'
			expect(page.locator('#status')).to_have_text(expected, timeout=8000)
			expect(page.get_by_role('button', name='Read keymap')).to_be_enabled()
			assert page.evaluate('mock.posts.length') == index + 1
			assert page.evaluate('mock.posts.at(-1)') == ['/api/v1/keymap', 'POST', TOKEN, 'application/octet-stream', 0, 'error', 'no-store']
		# fetch自体を置き換えず、ブラウザーが実際に生成するOriginを検査する。
		page = browser.new_page()
		origin = 'http://keycore.test'
		response_headers = dict(line.decode().split(': ', 1) for line in headers.split(b'\r\n')[1:])
		posts = []
		def route_request(route):
			request = route.request
			if request.url == origin + '/' and request.method == 'GET':
				route.fulfill(status=200, headers=response_headers, body=body)
			elif request.url == origin + '/api/v1/keymap' and request.method == 'POST':
				actual = request.all_headers()
				posts.append(actual)
				allowed = actual.get('origin') == origin and actual.get('x-keycore-csrf') == TOKEN and actual.get('content-type') == 'application/octet-stream'
				route.fulfill(status=200 if allowed else 403, headers={'Content-Type':'application/octet-stream','Content-Length':str(len(image)) if allowed else '0'}, body=image if allowed else b'')
			else:
				route.fulfill(status=404, body='')
		page.route(origin + '/**', route_request)
		page.goto(origin + '/')
		page.get_by_role('button', name='Read keymap').click()
		expect(page.locator('#status')).to_have_text('Board 00000007 / 1 layers / 1 keys', timeout=8000)
		assert len(posts) == 1 and posts[0].get('origin') == origin
		browser.close()
	print('manager HTTP UI browser tests PASS (7 mock cases and browser-generated Origin)')


if __name__ == '__main__':
	main()
