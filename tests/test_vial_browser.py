import os
import json
from pathlib import Path
import sys
import tempfile
import unittest
from playwright.sync_api import sync_playwright, expect

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tools'))
from import_vial import convert, inspect
from import_vial_history import BOARD, convert_history
from test_import_vial_history import example
from import_vial_complete import convert_complete
from test_import_vial_complete import example as complete_example


class VialBrowserTest(unittest.TestCase):
	def test_sss44_fg16(self):
		with sync_playwright() as pw:
			browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM','/usr/bin/chromium'),args=['--no-sandbox'])
			p=browser.new_page(accept_downloads=True)
			p.set_content((ROOT/'configurator/vial-import.html').read_text())
			p.locator('#board').fill('0x46473136')
			for keys,layers in [(44,1),(45,5),(44,5)]:
				data={'version':1,'layout':[[['KC_A']*(keys-1)+['KC_B']]]*layers}
				p.locator('#source').set_input_files({'name':'input.vil','mimeType':'application/json','buffer':json.dumps(data).encode()})
				p.locator('#inspect').click()
				if (keys,layers)!=(44,5):
					expect(p.locator('#status')).to_contain_text('SSS44 FG16 RAM')
					expect(p.locator('#confirm')).to_be_disabled()
					continue
				expect(p.locator('#status')).to_contain_text('変換可能')
				p.locator('#confirm').check()
				with p.expect_download() as dl: p.locator('#export').click()
				self.assertEqual(dl.value.path().read_bytes(),convert(data,0x46473136)[0])
				p.locator('#history').check()
				p.locator('#inspect').click()
				expect(p.locator('#status')).to_contain_text('KCHI migration requires SS44')
				expect(p.locator('#export')).to_be_disabled()
			browser.close()

	def test_import_review(self):
		with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
			root=Path(tmp)
			source=root/'layout.vil'
			order=root/'order.json'
			data={'version':1,'layout':[[['KC_A','KC_MS_L',-1]],[['KC_TRNS','QK_BOOT',-1]]],'settings':{'example':175}}
			source.write_text(json.dumps(data),encoding='utf-8')
			order.write_text(json.dumps([[0,1],[0,0]]),encoding='utf-8')
			original=source.read_bytes()
			browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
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
			browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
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

	def test_ss44_history_review(self):
		with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
			root=Path(tmp)
			source=root/'layout.vil'
			order=root/'order.json'
			data=example()
			data['tap_dance'].append(['KC_D','KC_NO','KC_E','KC_NO',200])
			mapping=[(0,k) for k in reversed(range(44))]
			source.write_text(json.dumps(data),encoding='utf-8')
			order.write_text(json.dumps(mapping),encoding='utf-8')
			original=source.read_bytes(),order.read_bytes()
			browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
			page=browser.new_page(accept_downloads=True)
			errors=[]
			page.on('pageerror',lambda e:errors.append(str(e)))
			page.set_content((ROOT/'configurator/vial-import.html').read_text(encoding='utf-8'))
			page.locator('#source').set_input_files(str(source))
			page.locator('#order').set_input_files(str(order))
			page.locator('#board').fill(hex(BOARD))
			page.locator('#inspect').click()
			expect(page.locator('#status')).to_contain_text('変換不可')
			page.locator('#history').check()
			page.locator('#inspect').click()
			expect(page.locator('#status')).to_contain_text('変換可能')
			expected,report=convert_history(data,mapping)
			self.assertEqual(json.loads(page.locator('#report').input_value()),json.loads(json.dumps(report)))
			expect(page.locator('#export')).to_be_disabled()
			page.locator('#confirm').check()
			with page.expect_download() as download:
				page.locator('#export').click()
			self.assertEqual(download.value.suggested_filename,'keycore-imported.kchi')
			self.assertEqual(Path(download.value.path()).read_bytes(),expected)
			self.assertEqual((source.read_bytes(),order.read_bytes()),original)
			page.locator('#history').uncheck()
			expect(page.locator('#export')).to_be_disabled()
			expect(page.locator('#confirm')).to_be_disabled()
			self.assertEqual(errors,[])
			browser.close()

	def test_ss44_history_rejections(self):
		with sync_playwright() as pw:
			browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
			page=browser.new_page()
			page.set_content((ROOT/'configurator/vial-import.html').read_text(encoding='utf-8'))
			page.locator('#history').check()
			page.locator('#allow_advanced').check()
			page.locator('#board').fill(hex(BOARD))
			for kind,reason in [('fallback','implicit repeated'),('undefined','undefined Tap Dance slot'),('capacity','capacity exceeded'),('term','invalid Tap Dance term')]:
				data=example()
				if kind=='fallback': data['tap_dance'][0][2]='KC_NO'
				if kind=='undefined': data['tap_dance']=[]
				if kind=='capacity': data['layout'][0][0]=['TD(0)']*44
				if kind=='term': data['tap_dance'][0][4]=0
				page.locator('#source').set_input_files({'name':'layout.vil','mimeType':'application/json','buffer':json.dumps(data).encode()})
				page.locator('#inspect').click()
				expect(page.locator('#status')).to_contain_text('変換不可')
				expect(page.locator('#export')).to_be_disabled()
				self.assertTrue(any(reason in e['reason'] for e in json.loads(page.locator('#report').input_value())['unsupported_keys']))
			page.locator('#board').fill('7')
			page.locator('#inspect').click()
			expect(page.locator('#status')).to_contain_text('requires SS44 Board ID')
			expect(page.locator('#export')).to_be_disabled()
			browser.close()

	def test_complete_import(self):
		with sync_playwright() as pw:
			browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
			page=browser.new_page(accept_downloads=True)
			errors=[]
			page.on('pageerror',lambda e:errors.append(str(e)))
			page.set_content((ROOT/'configurator/vial-import.html').read_text(encoding='utf-8'))
			page.locator('#board').fill(hex(BOARD))
			page.locator('#allow_advanced').check()
			page.locator('#complete').check()
			expect(page.locator('#allow_advanced')).not_to_be_checked()
			expect(page.locator('#allow_advanced')).to_be_disabled()
			for mapping, use_text in ((None, False), ([(0,k) for k in reversed(range(44))], False), (None, True)):
				data=complete_example()
				data['settings']['7']=240 if mapping or use_text else 0
				data['settings']['8']=1
				data['settings']['unknown']=12
				debounce=5 if use_text else 0; page.locator('#debounce').fill(str(debounce))
				if use_text:
					data['macro'][0]=[['text','aA1! ?']]
					data['layout'][0][0][15]='M1'; data['macro'][1]=[['tap','KC_G']]
					page.locator('#order').set_input_files([])
				data['layout'][0][0][0]='KC_P1';data['combo'][0][0]='KC_KP_1'
				data['layout'][0][0][7:15]=['KC_F13','KC_F24','KC_NUBS','KC_INT2','KC_LANG2','KC_EXLM','RCAG_T(KC_ESC)','HYPR(KC_PENT)']
				data['layout'][1][0][0]='KC_TRANSPARENT'
				if mapping:
					data['key_override'][0].update(options=0xb9, trigger_mods=0x22, suppressed_mods=0)
				page.locator('#source').set_input_files({'name':'layout.vil','mimeType':'application/json','buffer':json.dumps(data).encode()})
				if mapping:
					page.locator('#order').set_input_files({'name':'order.json','mimeType':'application/json','buffer':json.dumps(mapping).encode()})
				page.locator('#inspect').click()
				expect(page.locator('#status')).to_contain_text('変換可能')
				expected,report=convert_complete(data,mapping,debounce_ms=debounce)
				self.assertEqual(json.loads(page.locator('#report').input_value()),json.loads(json.dumps(report)))
				expect(page.locator('#export')).to_be_disabled()
				page.locator('#confirm').check()
				with page.expect_download() as download:
					page.locator('#export').click()
				self.assertEqual(Path(download.value.path()).read_bytes(),expected)
			page.locator('#order').set_input_files([])
			data=complete_example();data['macro'][0].append(['text','secret-test-value日本語'])
			page.locator('#source').set_input_files({'name':'layout.vil','mimeType':'application/json','buffer':json.dumps(data).encode()})
			expect(page.locator('#export')).to_be_disabled()
			page.locator('#inspect').click()
			expect(page.locator('#status')).to_contain_text('unsupported macro action')
			self.assertNotIn('secret-test-value日本語',page.locator('#status').inner_text())
			expect(page.locator('#export')).to_be_disabled()
			self.assertEqual(errors,[])
			browser.close()


if __name__=='__main__':
	unittest.main()
