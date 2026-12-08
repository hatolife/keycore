import importlib.util
import runpy
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

SPEC = importlib.util.spec_from_file_location('stage',Path(__file__).resolve().parents[1]/'scripts/stage-tinyusb-save.py')
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class StageTest(unittest.TestCase):
	def setUp(self):
		self.temp = tempfile.TemporaryDirectory()
		self.addCleanup(self.temp.cleanup)
		self.root = Path(self.temp.name)
		self.source, self.destination = self.root/'source',self.root/'destination'
		self.files = {
			'src/device/dcd.h': '  uint8_t event_id;\n',
			'src/device/usbd.c': '#include "device/dcd.h"\n  TU_ASSERT(osal_queue_send(_usbd_q, event, in_isr));\n        // Process control request\n        if (0 == epnum) {\n          usbd_control_xfer_cb(\n',
			'src/device/usbd_control.c': 'control\n',
			'src/portable/raspberrypi/rp2040/dcd_rp2040.c': 'dcd\n',
		}
		original = MODULE.BLOBS
		self.addCleanup(setattr,MODULE,'BLOBS',original)
		MODULE.BLOBS = {name:MODULE.blob(content.encode()) for name,content in self.files.items()}
		for name,content in self.files.items():
			p = self.source/name
			p.parent.mkdir(parents=True,exist_ok=True)
			p.write_bytes(content.encode())
		(self.source/'.git').write_text('gitdir: upstream')

	def test_stage(self):
		MODULE.stage(self.source,self.destination)
		for name,content in self.files.items():
			self.assertEqual((self.source/name).read_bytes(),content.encode())
		self.assertFalse((self.destination/'.git').exists())
		dcd = (self.destination/'src/device/dcd.h').read_text()
		usbd = (self.destination/'src/device/usbd.c').read_text()
		self.assertIn('uint32_t keycore_generation, keycore_setup;',dcd)
		self.assertIn('#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID\n  uint64_t keycore_oath_ticket;\n#endif',dcd)
		self.assertLess(usbd.index('keycore_usb_stamp_event('),usbd.index('keycore_usb_oath_stamp('))
		self.assertLess(usbd.index('keycore_usb_oath_stamp('),usbd.index('osal_queue_send(_usbd_q, &stamped'))
		self.assertIn('keycore_usb_oath_transfer(event.keycore_oath_ticket, ep_addr,',usbd)
		self.assertLess(usbd.index('keycore_usb_oath_transfer('),usbd.index('if (0 == epnum)'))
		self.assertLess(usbd.index('keycore_usb_save_traffic('),usbd.index('keycore_usb_stamp_event('))
		self.assertLess(usbd.index('keycore_usb_stamp_event('),usbd.index('osal_queue_send(_usbd_q, &stamped'))
		self.assertIn('keycore_usb_setup_event(event.keycore_generation, event.keycore_setup,',usbd)
		self.assertLess(usbd.index('keycore_usb_transfer_event('),usbd.index('usbd_control_xfer_cb('))
		self.assertEqual((self.destination/'src/device/usbd_control.c').read_text(),'control\n')
		with self.assertRaises(ValueError):
			MODULE.stage(self.source,self.destination)

	def test_tamper(self):
		(self.source/'src/device/usbd.c').write_text('changed')
		with self.assertRaises(ValueError):
			MODULE.stage(self.source,self.destination)
		self.assertFalse(self.destination.exists())

	def test_anchor(self):
		p = self.source/'src/device/usbd.c'
		p.write_text('unexpected but hash matches')
		MODULE.BLOBS['src/device/usbd.c'] = MODULE.blob(p.read_bytes())
		with self.assertRaises(ValueError):
			MODULE.stage(self.source,self.destination)
		self.assertFalse(self.destination.exists())

	def test_combined_stage(self):
		ncm = runpy.run_path(str(Path(__file__).resolve().parents[1]/'scripts/stage-tinyusb-ncm.py'))
		name = ncm['PATH']
		raw = b'''#include "net_device.h"\nstatic const ntb_parameters_t ntb_parameters = {\n  .wNdbInDivisor            = 1,\n  .wNdbOutDivisor           = 1,\n};\n  memset(&ncm_interface, 0, sizeof(ncm_interface));\n          ncm_interface.itf_data_alt = (uint8_t) request->wValue;\n'''
		p = self.source/name
		p.parent.mkdir(parents=True)
		p.write_bytes(raw)
		ncm['BLOB'] = MODULE.blob(raw)
		ncm['patch'].__globals__['BLOB'] = ncm['BLOB']
		with patch.object(MODULE.runpy,'run_path',return_value=ncm):
			MODULE.stage(self.source,self.destination,with_ncm=True)
			out = (self.destination/name).read_bytes()
			self.assertEqual(out,ncm['patch'](raw))
			self.assertIn(b'  .wNdbInDivisor            = 4,',out)
			self.assertIn(b'  .wNdbOutDivisor           = 4,',out)
			self.assertIn('keycore_usb_stamp_event', (self.destination/'src/device/usbd.c').read_text())
			self.assertEqual(p.read_bytes(),raw)
			for file,content in self.files.items():
				self.assertEqual((self.source/file).read_bytes(),content.encode())
			p.write_bytes(raw+b'changed')
			bad = self.root/'bad'
			with self.assertRaises(ValueError):
				MODULE.stage(self.source,bad,with_ncm=True)
			self.assertFalse(bad.exists())
			# NCMなしの従来構成はNCMファイルの変更を検査対象にしない。
			MODULE.stage(self.source,self.root/'save-only')
			self.assertEqual((self.root/'save-only'/name).read_bytes(),raw+b'changed')

	def test_nested(self):
		with self.assertRaises(ValueError):
			MODULE.stage(self.source,self.source/'nested')


if __name__ == '__main__':
	unittest.main()
