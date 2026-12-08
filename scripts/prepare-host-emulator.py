#!/usr/bin/env python3
import argparse
from pathlib import Path
import shutil


def replace_once(path, old, new):
	text = path.read_text()
	if text.count(old) != 1:
		raise RuntimeError(f'Unexpected upstream content: {path}')
	path.write_text(text.replace(old, new, 1))


def prepare(source, stage, minimal, rescue=False):
	# 製品ソースを変更せず、ローカル試験専用の作業コピーを作る。
	shutil.copytree(source, stage, ignore=shutil.ignore_patterns('.git'))
	emul = stage / 'pico-keys-sdk/src/usb/emulation/emulation.c'
	replace_once(emul, 'htonl(INADDR_ANY)', 'htonl(INADDR_LOOPBACK)')
	replace_once(emul, 'HID server listening on 0.0.0.0:', 'HID server listening on 127.0.0.1:')
	if rescue:
		# 隔離乱数評価の最小構成に限り、ループバックCCIDの救済APDU試験を有効にする。
		cmake = stage / 'CMakeLists.txt'
		if '# KeyCore isolated entropy evaluation' not in cmake.read_text():
			raise RuntimeError('Rescue test requires the isolated entropy stage')
		replace_once(cmake, '    set(USB_ITF_CCID 0)', '    set(USB_ITF_CCID 1)')
		with cmake.open('a') as f:
			f.write('\nif(NOT ENABLE_EMULATION)\n    message(FATAL_ERROR "Rescue CCID is host-test only")\nendif()\n')
		usb = stage / 'pico-keys-sdk/src/usb/usb.c'
		replace_once(usb, 'enabled_usb_itf = PHY_USB_ITF_HID;', 'enabled_usb_itf = PHY_USB_ITF_HID | PHY_USB_ITF_CCID;')
		return
	if not minimal:
		return
	# CCIDを除いたLinuxエミュレーションに必要なコンパイル条件だけを修正する。
	usb = stage / 'pico-keys-sdk/src/usb/usb.c'
	replace_once(usb, '#ifndef USB_ITF_CCID\n#include "device/usbd_pvt.h"', '#if !defined(USB_ITF_CCID) && !defined(ENABLE_EMULATION)\n#include "device/usbd_pvt.h"')
	replace_once(emul, 'int emul_init(const char *host, uint16_t port) {', 'int emul_init(const char *host, uint16_t port) {\n    (void) host;')
	replace_once(emul, 'uint32_t tud_vendor_n_write(uint8_t itf, const uint8_t *buffer, uint32_t n) {', '#ifdef USB_ITF_CCID\nuint32_t tud_vendor_n_write(uint8_t itf, const uint8_t *buffer, uint32_t n) {')
	replace_once(emul, '    return ret;\n}\n\n#ifdef USB_ITF_HID\nbool tud_hid_n_report', '    return ret;\n}\n#endif\n\n#ifdef USB_ITF_HID\nbool tud_hid_n_report')
	fido = stage / 'src/fido/fido.c'
	replace_once(fido, '#if defined(USB_ITF_CCID) || defined(ENABLE_EMULATION)\n    ccid_atr = atr_fido;', '#if defined(USB_ITF_CCID)\n    ccid_atr = atr_fido;')


def main():
	parser = argparse.ArgumentParser(description='Prepare a loopback-only host emulator source copy')
	parser.add_argument('source', type=Path)
	parser.add_argument('stage', type=Path)
	mode = parser.add_mutually_exclusive_group()
	mode.add_argument('--minimal', action='store_true')
	mode.add_argument('--rescue', action='store_true')
	args = parser.parse_args()
	prepare(args.source, args.stage, args.minimal, args.rescue)


if __name__ == '__main__':
	main()
