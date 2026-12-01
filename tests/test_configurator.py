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

if __name__=='__main__':
    unittest.main()
