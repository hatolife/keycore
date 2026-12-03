import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('stage_ss44_ram',Path(__file__).resolve().parents[1]/'scripts/stage-ss44-ram.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

SOURCE = b'void led_init(void) {\n    led_driver->init();\n}\n'


class StageTest(unittest.TestCase):
	def setUp(self):
		self.temp = tempfile.TemporaryDirectory()
		self.addCleanup(self.temp.cleanup)
		self.root = Path(self.temp.name)
		self.path = self.root/'pico-keys-sdk/src/led/led.c'
		self.path.parent.mkdir(parents=True)
		self.path.write_bytes(SOURCE)

	def test_success(self):
		with patch.object(module,'LED_BLOB',module.blob(SOURCE)):
			module.stage(self.root)
		text = self.path.read_text()
		self.assertIn('phy_data.led_driver != PHY_LED_DRIVER_WS2812 || phy_data.led_gpio != 16',text)
		self.assertLess(text.index('led_driver = &led_driver_dummy;'),text.index('led_driver->init();'))
		self.assertIn('led_driver == &led_driver_ws2812',text)
		self.assertLess(text.index('bool keycore_ss44_led_compatible(void);'),text.index('bool keycore_ss44_led_compatible(void) {'))
		self.assertNotIn('phy_data.led_gpio = 16',text)
		self.assertNotIn('phy_save(',text)
		with self.assertRaises(ValueError): module.stage(self.root)

	def test_wrong_blob(self):
		with self.assertRaises(ValueError): module.stage(self.root)
		self.assertEqual(self.path.read_bytes(),SOURCE)

	def test_git_checkout(self):
		(self.root/'pico-keys-sdk/.git').mkdir()
		with patch.object(module,'LED_BLOB',module.blob(SOURCE)):
			with self.assertRaises(ValueError): module.stage(self.root)
		self.assertEqual(self.path.read_bytes(),SOURCE)

	def test_wrong_anchor(self):
		bad = SOURCE.replace(b'led_driver->init()',b'init_led()')
		self.path.write_bytes(bad)
		with patch.object(module,'LED_BLOB',module.blob(bad)):
			with self.assertRaises(ValueError): module.stage(self.root)
		self.assertEqual(self.path.read_bytes(),bad)


if __name__ == '__main__':
	unittest.main()
