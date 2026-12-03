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
bool keycore_ss44_led_compatible(void) {
    return phy_data.led_driver == PHY_LED_DRIVER_WS2812 && phy_data.led_gpio == 16 &&
           led_driver == &led_driver_ws2812;
}
'''
	# 上流の厳格な宣言警告に従い、プロトタイプはファイルスコープに一度だけ置く。
	anchor = 'void led_blinking_task(void) {'
	if text.count(anchor) != 1:
		raise ValueError('unexpected LED task declaration anchor')
	text = text.replace(anchor, '''bool keycore_ss44_led_compatible(void);
#ifdef SS44_APPROVAL_SAVE_PREVIEW
extern bool keycore_ss44_config_notice(uint32_t, uint8_t*, uint8_t*);
#endif
#ifdef SS44_FIDO_LOCAL_PRESENCE
extern bool keycore_ss44_presence_notice(uint32_t, uint8_t*, uint8_t*);
#endif
void led_blinking_task(void) {''', 1)
	# 既存のLED処理でのみ表示する。明示的な点滅・FIDO・USB状態を優先する。
	anchor = '    uint8_t state = led_state;'
	if text.count(anchor) != 1:
		raise ValueError('unexpected LED task anchor')
	text = text.replace(anchor, '''#if defined(SS44_APPROVAL_SAVE_PREVIEW) || defined(SS44_FIDO_LOCAL_PRESENCE)
    static bool notice_active = false;
    static uint32_t notice_last_ms = 0;
    uint8_t notice_color = 0, notice_brightness = 0;
    bool notice_requested = false;
    if (keycore_ss44_led_compatible()) {
#ifdef SS44_FIDO_LOCAL_PRESENCE
        if (led_mode == MODE_BUTTON || led_mode == MODE_MOUNTED) {
            notice_requested = keycore_ss44_presence_notice(now, &notice_color, &notice_brightness);
        }
#endif
#ifdef SS44_APPROVAL_SAVE_PREVIEW
        if (!notice_requested && led_mode == MODE_MOUNTED) {
            notice_requested = keycore_ss44_config_notice(now, &notice_color, &notice_brightness);
        }
#endif
    }
    if (notice_requested) {
        const uint8_t colors[] = {LED_COLOR_OFF, LED_COLOR_CYAN, LED_COLOR_MAGENTA, LED_COLOR_RED, LED_COLOR_WHITE, LED_COLOR_YELLOW, LED_COLOR_GREEN, LED_COLOR_BLUE};
        if (!notice_active || now - notice_last_ms >= 20u) {
            led_driver->set_color(notice_color < sizeof(colors) ? colors[notice_color] : LED_COLOR_OFF,
                                  notice_brightness, 1.0f);
            notice_last_ms = now;
        }
        notice_active = true;
        return;
    }
    if (notice_active) {
        notice_active = false;
        last_led_update_ms = now - 3u;
        start_ms = stop_ms = now;
    }
#endif
    uint8_t state = led_state;''', 1)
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
