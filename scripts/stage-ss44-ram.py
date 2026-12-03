#!/usr/bin/env python3
"""SS44専用の実験ステージでLEDのGPIO競合を禁止する。"""
import argparse
import hashlib
from pathlib import Path
import sys

LED_BLOB = '145cafb84ed902c18e217b0d91cf882d153caef0'


def blob(raw):
	return hashlib.sha1(b'blob '+str(len(raw)).encode('ascii')+b'\0'+raw).hexdigest()


def stage(root):
	if (root/'.git').exists() or (root/'pico-keys-sdk/.git').exists():
		raise ValueError('refuse to modify upstream checkout')
	path = root/'pico-keys-sdk/src/led/led.c'
	raw = path.read_bytes()
	if blob(raw) != LED_BLOB:
		raise ValueError('unexpected LED source blob')
	text = raw.decode('utf-8')
	anchor = '    led_driver->init();'
	if text.count(anchor) != 1 or 'keycore_ss44_led_compatible' in text:
		raise ValueError('unexpected LED source anchor')
	# GP8だけでなくマトリクスや左右通信との競合も避けるため既定LEDだけを許容する。
	text = text.replace(anchor, '''    /* KeyCore SS44 experimental RAM configuration: do not drive other GPIOs. */
    if (phy_data.led_driver != PHY_LED_DRIVER_WS2812 || phy_data.led_gpio != 16) {
        led_driver = &led_driver_dummy;
    }
    led_driver->init();''', 1)
	text += '''
#if !defined(PICO_DEFAULT_WS2812_PIN) || PICO_DEFAULT_WS2812_PIN != 16
#error SS44 RAM experiment requires the RP2040-Zero LED configuration
#endif
bool keycore_ss44_led_compatible(void);
bool keycore_ss44_led_compatible(void) {
    return phy_data.led_driver == PHY_LED_DRIVER_WS2812 && phy_data.led_gpio == 16 &&
           led_driver == &led_driver_ws2812;
}
'''
	path.write_bytes(text.encode('utf-8'))


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('stage',type=Path)
	a = p.parse_args()
	try:
		stage(a.stage)
	except (OSError,ValueError) as error:
		print(error,file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())
