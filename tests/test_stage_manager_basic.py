import importlib.util
from pathlib import Path
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('stage_manager_basic',Path(__file__).resolve().parents[1]/'scripts/stage-manager-basic.py')
mod = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mod)
FILES = {
	'CMakeLists.txt':'include(pico-keys-sdk/picokeys_sdk_import.cmake)\n',
	'pico-keys-sdk/src/usb/usb.c': 'enabled_usb_itf = PHY_USB_ITF_HID | PHY_USB_ITF_KB | PHY_USB_ITF_LWIP;\n        ITF_LWIP = ITF_TOTAL++;\nstring_desc_itf[ITF_TOTAL - 1] = string_desc_arr[10];\n',
	'pico-keys-sdk/src/usb/usb_descriptors.c': '.bDeviceClass       = 0x00,\n    .bDeviceSubClass    = 0,\n    .bDeviceProtocol    = 0,\n                _desc_str[1 + chr_count++] = "0123456789ABCDEF"[(tud_network_mac_address[i] >> 0) & 0xf];\n            }\n#endif\n',
	'pico-keys-sdk/src/main.c':'    service_traffic();\n    rest_task();\n',
	'pico-keys-sdk/src/usb/lwip/lwipopts.h':'#define LWIP_SINGLE_NETIF               1\n',
	'pico-keys-sdk/src/led/led.c':'static uint32_t led_mode = MODE_NOT_MOUNTED;\n    uint8_t state = led_state;\n',
}


class StageManagerBasicTest(unittest.TestCase):
	def fixture(self, root, files):
		for name,text in files.items():
			path = root/name
			path.parent.mkdir(parents=True,exist_ok=True)
			path.write_text(text)

	def test_stage(self):
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			self.fixture(root,FILES)
			mod.stage(root)
			cm = (root/'CMakeLists.txt').read_text()
			self.assertIn('if(USB_ITF_LWIP OR NOT KEYCORE_MANAGER_NCM_PREVIEW',cm)
			self.assertIn('add_compile_definitions(USB_ITF_LWIP=1 KEYCORE_MANAGER_NCM_PREVIEW=1)',cm)
			self.assertNotIn('set(USB_ITF_LWIP',cm)
			self.assertIn('pico_lwip pico_lwip_nosys pico_unique_id',cm)
			self.assertIn('target_compile_definitions(pico_fido PRIVATE SO_REUSE=1)',cm)
			self.assertIn('manager_ncm_preview.cpp',cm)
			self.assertIn('pico_enable_stdio_uart(pico_fido 0)',cm)
			self.assertEqual((root/'pico-keys-sdk/src/usb/lwip/lwipopts.h').read_text(),'#define LWIP_SINGLE_NETIF               0\n')
			self.assertNotIn('KEYCORE_MANAGER_NCM_AUTO_START',cm)
			led = (root/'pico-keys-sdk/src/led/led.c').read_text()
			self.assertIn('keycore_manager_preview_led_status()',led)
			self.assertIn('const uint32_t pulse_span = (status - 1u) * 500u + 250u;',led)
			self.assertIn('const uint32_t period = pulse_span + 1000u;',led)
			self.assertIn('const bool on = status == 9u || (phase < pulse_span && phase % 500u < 250u);',led)
			self.assertIn('manager_start_ms = now;',led)
			self.assertIn('led_mode == MODE_MOUNTED || led_mode == MODE_NOT_MOUNTED',led)
			self.assertNotIn('KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC',cm)
			self.assertIn('ITF_LWIP = ITF_TOTAL++;\n        ++ITF_TOTAL;', (root/'pico-keys-sdk/src/usb/usb.c').read_text())
			self.assertIn('.bDeviceClass       = 0xEF,', (root/'pico-keys-sdk/src/usb/usb_descriptors.c').read_text())
			self.assertIn('                _desc_str[1 + chr_count++] = "0123456789ABCDEF"[(tud_network_mac_address[i] >> 0) & 0xf];\n            }\n            _desc_str[0] = (TUSB_DESC_STRING << 8) | (2 * chr_count + 2);\n            return _desc_str;\n#endif', (root/'pico-keys-sdk/src/usb/usb_descriptors.c').read_text())
			self.assertEqual((root/'pico-keys-sdk/src/main.c').read_text(),'    service_traffic();\n')
			with self.assertRaises(ValueError):
				mod.stage(root)

	def test_auto_start_stage(self):
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			self.fixture(root,FILES)
			with self.assertRaises(ValueError):
				mod.stage(root,ss44=True,auto_start=True)
			for name,text in FILES.items():
				self.assertEqual((root/name).read_text(),text)
			mod.stage(root,auto_start=True)
			self.assertIn('KEYCORE_MANAGER_NCM_AUTO_START=1',(root/'CMakeLists.txt').read_text())
			self.assertEqual((root/'pico-keys-sdk/src/usb/lwip/lwipopts.h').read_text(),'#define LWIP_SINGLE_NETIF               0\n')

	def test_gpio_diagnostic_stage(self):
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			self.fixture(root,FILES)
			for options in ({'ss44':True,'gpio_diagnostic':True},{'auto_start':True,'gpio_diagnostic':True}):
				with self.assertRaises(ValueError):
					mod.stage(root,**options)
				for name,text in FILES.items():
					self.assertEqual((root/name).read_text(),text)
			mod.stage(root,gpio_diagnostic=True)
			cm = (root/'CMakeLists.txt').read_text()
			self.assertIn('KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC=1',cm)
			self.assertNotIn('KEYCORE_MANAGER_NCM_AUTO_START',cm)

	def test_ss44_stage(self):
		with tempfile.TemporaryDirectory() as directory:
			root = Path(directory)
			self.fixture(root,FILES)
			mod.stage(root,ss44=True)
			cm = (root/'CMakeLists.txt').read_text()
			self.assertIn('NOT KEYCORE_SS44_MANAGER_NCM_PREVIEW',cm)
			self.assertIn('NOT KEYCORE_SS44_HISTORY48_PREVIEW',cm)
			self.assertIn('NOT KEYCORE_SS44_FIDO_LOCAL_PRESENCE',cm)
			self.assertIn('add_compile_definitions(USB_ITF_LWIP=1 SS44_MANAGER_NCM_PREVIEW=1)',cm)
			self.assertNotIn('manager_ncm_preview.cpp',cm)
			self.assertNotIn('pico_enable_stdio_uart(pico_fido 0)',cm)
			self.assertEqual((root/'pico-keys-sdk/src/usb/lwip/lwipopts.h').read_text(),'#define LWIP_SINGLE_NETIF               0\n')
			self.assertNotIn('KEYCORE_MANAGER_NCM_AUTO_START',cm)
			self.assertEqual((root/'pico-keys-sdk/src/led/led.c').read_text(),FILES['pico-keys-sdk/src/led/led.c'])
			self.assertIn('pico_lwip pico_lwip_nosys pico_unique_id',cm)
			self.assertIn('                _desc_str[1 + chr_count++] = "0123456789ABCDEF"[(tud_network_mac_address[i] >> 0) & 0xf];\n            }\n            _desc_str[0] = (TUSB_DESC_STRING << 8) | (2 * chr_count + 2);\n            return _desc_str;\n#endif', (root/'pico-keys-sdk/src/usb/usb_descriptors.c').read_text())
			self.assertNotIn('rest_task', (root/'pico-keys-sdk/src/main.c').read_text())

	def test_reject_unsafe_or_changed_stage(self):
		for path, suffix in (('pico-keys-sdk/src/usb/usb.c','ITF_HID_CONFIG'),('pico-keys-sdk/src/usb/usb_descriptors.c','desc_hid_report_config'),('pico-keys-sdk/src/main.c','    rest_task();\n')):
			with tempfile.TemporaryDirectory() as directory:
				root = Path(directory)
				files = dict(FILES)
				files[path] += suffix
				self.fixture(root,files)
				with self.assertRaises(ValueError):
					mod.stage(root)
				for name,text in files.items():
					self.assertEqual((root/name).read_text(),text)


if __name__ == '__main__':
	unittest.main()
