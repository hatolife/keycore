import json
from pathlib import Path
import sys
import tempfile
import unittest
from playwright.sync_api import sync_playwright, expect

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from import_vial import convert, inspect


class VialBrowserTest(unittest.TestCase):
	def test_import_review(self):
		with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
			root=Path(tmp)
			source=root/'layout.vil'
			order=root/'order.json'
			data={'version':1,'layout':[[['KC_A','KC_MS_L',-1]],[['KC_TRNS','QK_BOOT',-1]]],'settings':{'example':175}}
			source.write_text(json.dumps(data),encoding='utf-8')
			order.write_text(json.dumps([[0,1],[0,0]]),encoding='utf-8')
			original=source.read_bytes()
			browser=pw.chromium.launch(executable_path='/usr/bin/chromium',args=['--no-sandbox'])
			page=browser.new_page(accept_downloads=True)
			errors=[]
			page.on('pageerror',lambda e:errors.append(str(e)))
			page.set_content((ROOT/'configurator/vial-import.html').read_text(encoding='utf-8'))
			page.locator('#source').set_input_files(str(source))
			page.locator('#order').set_input_files(str(order))
			page.locator('#board').fill('7')
			page.locator('#inspect').click()
			expect(page.locator('#status')).to_contain_text('変換不可')
			expect(page.locator('#export')).to_be_disabled()
			page.locator('#drop_mouse').check()
			page.locator('#drop_boot').check()
			page.locator('#inspect').click()
			expect(page.locator('#status')).to_contain_text('変換可能')
			expected,report=convert(data,7,[(0,1),(0,0)],True,True)
			self.assertEqual(json.loads(page.locator('#report').input_value()),json.loads(json.dumps(report)))
			expect(page.locator('#export')).to_be_disabled()
			page.locator('#confirm').check()
			with page.expect_download() as download:
				page.locator('#export').click()
			out=root/'converted.kckm'
			download.value.save_as(str(out))
			self.assertEqual(out.read_bytes(),expected)
			self.assertEqual(source.read_bytes(),original)
			page.locator('#board').fill('8')
			expect(page.locator('#export')).to_be_disabled()
			expect(page.locator('#confirm')).to_be_disabled()
			self.assertEqual(errors,[])
			browser.close()

	def test_tap_dance_rejected(self):
		with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
			source=Path(tmp)/'layout.vil'
			data={'version':1,'layout':[[['TD(0)','TD(2)','KC_A']]],'tap_dance':[['KC_A','KC_B','KC_C','KC_NO',175]]}
			source.write_text(json.dumps(data),encoding='utf-8')
			browser=pw.chromium.launch(executable_path='/usr/bin/chromium',args=['--no-sandbox'])
			page=browser.new_page()
			page.set_content((ROOT/'configurator/vial-import.html').read_text(encoding='utf-8'))
			page.locator('#source').set_input_files(str(source))
			page.locator('#board').fill('7')
			page.locator('#allow_advanced').check()
			page.locator('#inspect').click()
			expect(page.locator('#status')).to_contain_text('変換不可')
			expect(page.locator('#export')).to_be_disabled()
			report=json.loads(page.locator('#report').input_value())
			self.assertEqual(report,json.loads(json.dumps(inspect(data,7,allow_advanced=True))))
			browser.close()


if __name__=='__main__':
	unittest.main()
