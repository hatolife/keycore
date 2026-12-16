import os
import struct
import tempfile
import unittest
import zlib
from pathlib import Path
from playwright.sync_api import sync_playwright, expect


class ConfiguratorTest(unittest.TestCase):
    def test_edit(self):
        root=Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
            path=Path(tmp)/'input.kckm'
            data=struct.pack('<4sBBHI',b'KCKM',1,2,2,7)+bytes([4,0,0,0,5,0,0,0,0,0,0,2,6,0,1,1])
            path.write_bytes(data+struct.pack('<I',zlib.crc32(data)))
            browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
            page=browser.new_page(accept_downloads=True)
            errors=[]
            page.on('pageerror',lambda e:errors.append(str(e)))
            page.set_content((root/'configurator/index.html').read_text())
            page.locator('#file').set_input_files(str(path))
            page.locator('#keys button').first.click()
            page.locator('#kind').select_option('modtap')
            page.locator('#usage').fill('7')
            page.locator('#mods').fill('2')
            page.locator('#apply').click()
            self.assertIn('MT',page.locator('#keys button').first.inner_text())
            page.locator('#layer').select_option('1')
            self.assertEqual(page.locator('#kind').input_value(),'transparent')
            with page.expect_download() as download:
                page.locator('#download').click()
            out=Path(tmp)/'out.kckm'
            download.value.save_as(str(out))
            b=out.read_bytes()
            self.assertEqual(b[12:16],bytes([7,2,0,1]))
            self.assertEqual(b[16:-4],data[16:])
            self.assertEqual(zlib.crc32(b[:-4]),struct.unpack('<I',b[-4:])[0])
            path=Path(tmp)/"corrupt.kckm"
            path.write_bytes(b[:-1]+bytes([b[-1]^1]))
            page.locator('#file').set_input_files(str(path))
            expect(page.locator("#download")).to_be_disabled()
            self.assertIn('CRC',page.locator('#status').inner_text())
            self.assertEqual(errors,[])
            browser.close()

    def test_usage_selection(self):
        root=Path(__file__).resolve().parents[1]
        with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
            path=Path(tmp)/'input.kckm'
            data=struct.pack('<4sBBHI',b'KCKM',1,2,2,7)+bytes([0x8a,0,0,0,200,0,0,0,0,0,0,2,6,0,1,1])
            path.write_bytes(data+struct.pack('<I',zlib.crc32(data)))
            browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
            page=browser.new_page(accept_downloads=True)
            page.set_content((root/'configurator/index.html').read_text())
            page.locator('#file').set_input_files(str(path))
            first=page.locator('#keys button').first
            second=page.locator('#keys button').nth(1)
            first.click()
            expect(first).to_contain_text('変換')
            self.assertEqual(page.locator('#usage-choice').input_value(),'138')
            page.locator('#usage-choice').select_option('139')
            self.assertEqual(page.locator('#usage').input_value(),'139')
            page.locator('#apply').click()
            expect(first).to_contain_text('無変換')
            second.click()
            self.assertEqual(page.locator('#usage-choice').input_value(),'')
            self.assertEqual(page.locator('#usage').input_value(),'200')
            page.locator('#usage').fill('58')
            self.assertEqual(page.locator('#usage-choice').input_value(),'58')
            page.locator('#apply').click()
            expect(second).to_contain_text('F1')
            page.locator('#layer').select_option('1')
            first.click()
            expect(page.locator('#usage-choice')).to_be_disabled()
            with page.expect_download() as download:
                page.locator('#download').click()
            out=Path(tmp)/'out.kckm'
            download.value.save_as(str(out))
            b=out.read_bytes()
            self.assertEqual(b[12:20],bytes([139,0,0,0,58,0,0,0]))
            self.assertEqual(b[20:-4],data[20:])
            self.assertEqual(zlib.crc32(b[:-4]),struct.unpack('<I',b[-4:])[0])
            browser.close()

    def test_ss44_layout(self):
        root=Path(__file__).resolve().parents[1]
        # 公開keyboard.jsonの配置順に、キーIDと座標を対応させる。
        expected=[(5,0,.5),(4,1,0),(3,2,0),(2,3,0),(1,4,0),(0,5,.25),(22,8,.25),(23,9,0),(24,10,0),(25,11,0),(26,12,0),(27,13,.5),
                  (11,0,1.5),(10,1,1),(9,2,1),(8,3,1),(7,4,1),(6,5,1.25),(28,8,1.25),(29,9,1),(30,10,1),(31,11,1),(32,12,1),(33,13,1.5),
                  (17,0,2.5),(16,1,2),(15,2,2),(14,3,2),(13,4,2),(12,5,2.25),(34,8,2.25),(35,9,2),(36,10,2),(37,11,2),(38,12,2),(39,13,2.5),
                  (21,3.5,3),(20,4.5,3),(19,5.5,3.25),(18,6.5,3.5),(40,7.5,3.5),(41,8.5,3.25),(42,9.5,3),(43,10.5,3)]
        with tempfile.TemporaryDirectory() as tmp, sync_playwright() as pw:
            path=Path(tmp)/'ss44.kckm'
            data=struct.pack('<4sBBHI',b'KCKM',1,5,44,0x53533434)+bytes([4,0,0,0])*220
            path.write_bytes(data+struct.pack('<I',zlib.crc32(data)))
            browser=pw.chromium.launch(executable_path=os.environ.get('KEYCORE_CHROMIUM', '/usr/bin/chromium'),args=['--no-sandbox'])
            page=browser.new_page(accept_downloads=True,viewport={'width':600,'height':900})
            errors=[]
            page.on('pageerror',lambda e:errors.append(str(e)))
            page.set_content((root/'configurator/index.html').read_text())
            page.locator('#file').set_input_files(str(path))
            keys=page.locator('#keys button')
            expect(keys).to_have_count(44)
            actual=keys.evaluate_all('(buttons)=>buttons.map(b=>[Number(b.dataset.keyId),Number(b.style.gridColumnStart),Number(b.style.gridRowStart)])')
            self.assertEqual(actual,[[k,int(x*4+1),int(y*4+1)] for k,x,y in expected])
            self.assertTrue(page.locator('#key-scroll').evaluate('(e)=>e.scrollWidth>e.clientWidth'))
            target=page.locator('[data-key-id="43"]')
            target.click()
            expect(page.locator('#selected')).to_have_text('キー 43')
            page.locator('#layer').select_option('4')
            page.locator('#usage').fill('58')
            page.locator('#apply').click()
            expect(target).to_contain_text('F1')
            page.locator('#layout-mode').select_option('id')
            self.assertEqual(keys.evaluate_all('(bs)=>bs.map(b=>Number(b.dataset.keyId))'),list(range(44)))
            expect(target).to_have_attribute('aria-pressed','true')
            page.locator('#layout-mode').select_option('physical')
            expect(target).to_have_attribute('aria-pressed','true')
            with page.expect_download() as download:
                page.locator('#download').click()
            out=Path(tmp)/'out.kckm'
            download.value.save_as(str(out))
            b=out.read_bytes()
            self.assertEqual(b[:-4],data[:-4]+bytes([58,0,0,0]))
            self.assertEqual(zlib.crc32(b[:-4]),struct.unpack('<I',b[-4:])[0])
            for board,layers,count in [(7,5,44),(0x53533434,4,44),(0x53533434,5,43)]:
                other=struct.pack('<4sBBHI',b'KCKM',1,layers,count,board)+bytes([4,0,0,0])*(layers*count)
                page.locator('#file').set_input_files({'name':'other.kckm','mimeType':'application/octet-stream','buffer':other+struct.pack('<I',zlib.crc32(other))})
                expect(page.locator('#layout-control')).to_be_hidden()
                expect(keys).to_have_count(count)
                self.assertEqual(keys.evaluate_all('(bs)=>bs.map(b=>Number(b.dataset.keyId))'),list(range(count)))
                if board==0x53533434:
                    expect(page.locator('#layout-note')).to_contain_text('一致しない')
            self.assertEqual(errors,[])
            browser.close()

if __name__=='__main__':
    unittest.main()
