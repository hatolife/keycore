#!/usr/bin/env python3
"""隔離ステージのキーボード記述子からOATH用IN番号を取得する。"""
import argparse
from pathlib import Path


def stage(root):
	if (root/'.git').exists() or (root/'pico-keys-sdk/.git').exists():
		raise ValueError('refuse to modify upstream checkout')
	path = root/'pico-keys-sdk/src/usb/usb_descriptors.c'
	text = path.read_text(encoding='utf-8')
	anchor = '    EPNUM_TOTAL\n};\n'
	if text.count(anchor) != 1 or 'uint8_t keycore_oath_keyboard_endpoint(void)' in text or text.count('    EPNUM_HID_KB,\n') != 1 or '(uint8_t)TUSB_DIR_IN_MASK | EPNUM_HID_KB,' not in text:
		raise ValueError('unexpected keyboard descriptor source')
	# インターフェース数に伴う列挙値の変化を記述子と共有する。通常版には関数を生成しない。
	text = text.replace(anchor, anchor + '''
#if defined(KEYCORE_OATH_HID) && KEYCORE_OATH_HID
uint8_t keycore_oath_keyboard_endpoint(void);
uint8_t keycore_oath_keyboard_endpoint(void) {
#ifdef USB_ITF_HID
    return EPNUM_HID_KB > 0 && EPNUM_HID_KB <= 15 ? (uint8_t)(TUSB_DIR_IN_MASK | EPNUM_HID_KB) : 0;
#else
    return 0;
#endif
}
#endif
''', 1)
	path.write_text(text, encoding='utf-8')


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('stage',type=Path)
	stage(parser.parse_args().stage)
