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
            browser=pw.chromium.launch(executable_path='/usr/bin/chromium',args=['--no-sandbox'])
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
            browser=pw.chromium.launch(executable_path='/usr/bin/chromium',args=['--no-sandbox'])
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

if __name__=='__main__':
    unittest.main()
