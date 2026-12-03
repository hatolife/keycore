#!/usr/bin/env python3
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('stage_tinyusb_ncm', Path(__file__).resolve().parents[1]/'scripts/stage-tinyusb-ncm.py')
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
FIXTURE = b'''#include "net_device.h"
void netd_init(void) {
  memset(&ncm_interface, 0, sizeof(ncm_interface));
}
void set_interface(void) {
          ncm_interface.itf_data_alt = (uint8_t) request->wValue;
          tud_network_recv_renew_r(rhport);
}
'''


class StageNcmTest(unittest.TestCase):
	def test_patch_and_copy(self):
		with tempfile.TemporaryDirectory() as root, patch.object(mod,'BLOB',mod.blob(FIXTURE)):
			source, dest = Path(root)/'source', Path(root)/'stage'
			path = source/mod.PATH
			path.parent.mkdir(parents=True)
			path.write_bytes(FIXTURE)
			(source/'other').write_text('unchanged')
			mod.stage(source,dest)
			out = (dest/mod.PATH).read_text()
			self.assertEqual(path.read_bytes(),FIXTURE)
			self.assertEqual((dest/'other').read_text(),'unchanged')
			self.assertEqual(out.count('keycore_ncm_reset();'),1)
			self.assertLess(out.index('keycore_ncm_alternate(ncm_interface'),out.index('tud_network_recv_renew_r'))
			with self.assertRaises(ValueError):
				mod.stage(source,dest)
			with self.assertRaises(ValueError):
				mod.stage(source,source/'nested')
			with self.assertRaises(ValueError):
				mod.patch(FIXTURE+b'changed')

	def test_bad_anchors(self):
		for raw in (FIXTURE.replace(b'#include "net_device.h"\n',b''),FIXTURE+FIXTURE):
			with patch.object(mod,'BLOB',mod.blob(raw)), self.assertRaises(ValueError):
				mod.patch(raw)


if __name__ == '__main__':
	unittest.main()
