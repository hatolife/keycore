#!/usr/bin/env python3
"""固定版Pico FidoのPIN試行制限をManagerと共通化する。"""
import argparse
from pathlib import Path


def prepare(stage):
	path = stage / 'src/fido/cbor_client_pin.c'
	text = path.read_text()
	anchor = 'uint8_t new_pin_mismatches = 0;'
	if text.count(anchor) != 1 or 'manager_cm_pin.inc' in text:
		raise RuntimeError(f'Unexpected PIN helper anchor: {path}')
	text = text.replace(anchor, anchor + '\n#include "manager_cm_pin.inc"')
	start = '        if (!load_pin_data(ef_pin, pin_data, &pin_data_len)) {'
	end = '        bool power_cycle_locked = (pin_data[0] & PIN_RETRY_POWER_CYCLE) != 0;'
	verify_start = '        uint8_t dhash[32]'
	verify_end = '        if (off == 2) {'
	# 標準のPIN変更・トークン取得で、復号前の試行消費順序を維持する。
	for branch in ('subcommand == 0x4', 'subcommand == 0x9 || subcommand == 0x5'):
		at = text.index(branch)
		a = text.index(start, at)
		b = text.index(end, a) + len(end)
		text = text[:a] + '''        ret = keycore_pin_consume_retry(pin_data, &pin_data_len);
        if (ret != 0) {
            mbedtls_platform_zeroize(sharedSecret, sizeof(sharedSecret));
            CBOR_ERROR(ret);
        }''' + text[b:]
		a = text.index(verify_start, a)
		b = text.index(verify_end, a)
		# 検証失敗時は局所秘密を明示消去する。従来の移行処理は変更しない。
		text = text[:a] + '''        uint8_t off = 0;
        ret = keycore_pin_verify_consumed(paddedNewPin, pin_data, pin_data_len, &off);
        if (ret != 0) {
            mbedtls_platform_zeroize(sharedSecret, sizeof(sharedSecret));
            mbedtls_platform_zeroize(paddedNewPin, sizeof(paddedNewPin));
            mbedtls_platform_zeroize(pin_data, sizeof(pin_data));
            CBOR_ERROR(ret);
        }
''' + text[b:]
		# 変更PINの後段では新PINハッシュ用にdhashが必要。取得側では不要。
		if branch == 'subcommand == 0x4':
			text = text[:a] + text[a:].replace('        uint8_t off = 0;', '        uint8_t dhash[32] = {0}, off = 0;', 1)
			# 製品ステージにある既存cleanup属性も保持する。
			if '#include "pin_secret_cleanup.h"' in text:
				text = text[:a] + text[a:].replace('uint8_t dhash[32] = {0}', 'uint8_t dhash[32] KEYCORE_PIN_WIPE(32) = {0}', 1)
	path.write_text(text)


if __name__ == '__main__':
	parser = argparse.ArgumentParser()
	parser.add_argument('stage', type=Path)
	prepare(parser.parse_args().stage)
