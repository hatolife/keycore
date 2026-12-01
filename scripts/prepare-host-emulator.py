#!/usr/bin/env python3
import argparse
from pathlib import Path
import shutil


def replace_once(path, old, new):
	text = path.read_text()
	if text.count(old) != 1:
		raise RuntimeError(f'Unexpected upstream content: {path}')
	path.write_text(text.replace(old, new, 1))


def prepare(source, stage, minimal):
	# 製品ソースを変更せず、ローカル試験専用の作業コピーを作る。
	shutil.copytree(source, stage, ignore=shutil.ignore_patterns('.git'))
	emul = stage / 'pico-keys-sdk/src/usb/emulation/emulation.c'
	replace_once(emul, 'htonl(INADDR_ANY)', 'htonl(INADDR_LOOPBACK)')
	replace_once(emul, 'HID server listening on 0.0.0.0:', 'HID server listening on 127.0.0.1:')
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
	parser.add_argument('--minimal', action='store_true')
	args = parser.parse_args()
	prepare(args.source, args.stage, args.minimal)


if __name__ == '__main__':
	main()
