import importlib.util
from pathlib import Path
import tempfile
import shutil
import subprocess
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('stage_ss44_ram',Path(__file__).resolve().parents[1]/'scripts/stage-ss44-ram.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)

SOURCE = b'void led_blinking_task(void) {\n    uint8_t state = led_state;\n}\nvoid led_init(void) {\n    led_driver->init();\n}\n'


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

	def test_driver_selection(self):
		# Cコンパイラが使える環境では上流の厳格警告とドライバー分岐を模擬する。
		compilers = [cc for cc in ('gcc','clang') if shutil.which(cc)]
		if not compilers:
			self.skipTest('requires gcc or clang')
		source = b'''#include <stdbool.h>
#include <stdint.h>
#include <assert.h>
#define PICO_DEFAULT_WS2812_PIN 16
#define PHY_LED_DRIVER_WS2812 3
static struct {unsigned led_driver,led_gpio;} phy_data;
static int dummy_calls,real_calls;
static void dummy_init(void){ ++dummy_calls; }
static void real_init(void){ ++real_calls; }
static void set_color(uint8_t color,uint32_t brightness,float progress){ (void)color; (void)brightness; (void)progress; }
static struct driver {void (*init)(void); void (*set_color)(uint8_t,uint32_t,float);} led_driver_dummy={dummy_init,set_color},led_driver_ws2812={real_init,set_color},*led_driver;
#define MODE_MOUNTED 1
#define LED_COLOR_OFF 0
#define LED_COLOR_CYAN 1
#define LED_COLOR_MAGENTA 2
#define LED_COLOR_RED 3
#define LED_COLOR_WHITE 4
#define LED_COLOR_YELLOW 5
#define LED_COLOR_GREEN 6
#define LED_COLOR_BLUE 7
#ifdef SS44_APPROVAL_SAVE_PREVIEW
static uint32_t led_mode=MODE_MOUNTED;
#endif
void led_blinking_task(void);
void led_blinking_task(void) {
    static uint8_t led_state=0;
#ifdef SS44_APPROVAL_SAVE_PREVIEW
    static uint32_t last_led_update_ms=0,start_ms=0,stop_ms=0;
    uint32_t now=100;
#endif
    uint8_t state = led_state;
    (void)state;
#ifdef SS44_APPROVAL_SAVE_PREVIEW
    (void)last_led_update_ms; (void)start_ms; (void)stop_ms;
#endif
}
void led_init(void);
void led_init(void) {
    led_driver = &led_driver_ws2812;
    led_driver->init();
}
'''
		self.path.write_bytes(source)
		with patch.object(module,'LED_BLOB',module.blob(source)):
			module.stage(self.root)
		self.path.write_text(self.path.read_text()+'''
#ifdef SS44_APPROVAL_SAVE_PREVIEW
bool keycore_ss44_config_notice(uint32_t now,uint8_t* color,uint8_t* brightness){
    (void)now; *color=1; *brightness=4; return true;
}
#endif
int main(void){
    phy_data.led_driver=3; phy_data.led_gpio=16; led_init();
    assert(keycore_ss44_led_compatible() && real_calls==1 && dummy_calls==0);
    led_blinking_task();
    for(unsigned driver=0;driver<=4;++driver){
        for(unsigned pin=0;pin<30;++pin){
            const int expected=driver==3 && pin==16;
            int prev_real=real_calls,prev_dummy=dummy_calls;
            phy_data.led_driver=driver; phy_data.led_gpio=pin; led_init();
            assert(keycore_ss44_led_compatible()==expected);
            assert(real_calls==prev_real+expected && dummy_calls==prev_dummy+!expected);
            assert(phy_data.led_driver==driver && phy_data.led_gpio==pin);
        }
    }
    phy_data.led_driver=3; phy_data.led_gpio=16; led_init();
    phy_data.led_gpio=8; assert(!keycore_ss44_led_compatible());
    return 0;
}
''')
		for cc in compilers:
			with self.subTest(compiler=cc):
				exe = self.root/(cc+'.exe')
				for defs in ([],['-DSS44_APPROVAL_SAVE_PREVIEW=1']):
					subprocess.run([cc,'-std=c11','-Wall','-Wextra','-Werror','-Wmissing-prototypes','-Wnested-externs','-Wredundant-decls',*defs,str(self.path),'-o',str(exe)],check=True)
					subprocess.run([str(exe)],check=True)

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
