#!/usr/bin/env python3
"""隔離ステージのキーボードHIDだけをNKRO評価版に対応させる。"""
import argparse
from pathlib import Path


def replace(text, old, new):
	if text.count(old) != 1:
		raise ValueError('unexpected NKRO anchor')
	return text.replace(old, new, 1)


def stage(root):
	if (root/'.git').exists() or (root/'pico-keys-sdk/.git').exists():
		raise ValueError('refuse to modify upstream checkout')
	desc = root/'pico-keys-sdk/src/usb/usb_descriptors.c'
	hid = root/'pico-keys-sdk/src/usb/hid/hid.c'
	d, h = desc.read_text(), hid.read_text()
	if 'KEYCORE_NKRO_REPORT_DESCRIPTOR' in d or 'keycore_ss44_nkro_get' in h:
		raise ValueError('already staged')
	anchor = 'uint8_t const desc_hid_report_kb[] = {\n'
	d = replace(d, anchor, '#ifdef SS44_NKRO_PREVIEW\n#include "nkro_descriptor.h"\n#endif\n'+anchor+'#ifdef SS44_NKRO_PREVIEW\n    KEYCORE_NKRO_REPORT_DESCRIPTOR\n#else\n')
	old = 'HID_FEATURE( HID_DATA | HID_VARIABLE | HID_ABSOLUTE),)\n};'
	d = replace(d, old, old.replace('\n};','\n#endif\n};'))
	line = '        const uint8_t desc_kb[] = { TUD_HID_DESCRIPTOR(ITF_KEYBOARD, ITF_KEYBOARD + 6, HID_ITF_PROTOCOL_NONE, sizeof(desc_hid_report_kb), (uint8_t)TUSB_DIR_IN_MASK | EPNUM_HID_KB, 16, 5) };'
	d = replace(d, line, '#ifdef SS44_NKRO_PREVIEW\n'+line.replace('HID_ITF_PROTOCOL_NONE','HID_ITF_PROTOCOL_KEYBOARD').replace('16, 5','32, 5')+'\n#else\n'+line+'\n#endif')
	signature = 'uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type, uint8_t *buffer, uint16_t reqlen) {'
	h = replace(h, signature, '#ifdef SS44_NKRO_PREVIEW\nextern uint16_t keycore_ss44_nkro_get(uint8_t*, uint16_t);\n#endif\n'+signature+'\n#ifdef SS44_NKRO_PREVIEW\n    if (itf == ITF_HID_KB) {\n        if (report_id != 0 || report_type != HID_REPORT_TYPE_INPUT) { return 0; }\n        return keycore_ss44_nkro_get(buffer, reqlen);\n    }\n#endif')
	# 両ファイルの検査に成功した後だけ変更する。
	desc.write_text(d)
	hid.write_text(h)


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('stage', type=Path)
	stage(parser.parse_args().stage)
