#!/usr/bin/env python3
"""PIN設定直後に実験用内部検証を呼ぶ隔離ホスト試験用ステージを作る。"""
import argparse
from pathlib import Path


def prepare(stage):
	path = stage / 'src/fido/cbor_client_pin.c'
	text = path.read_text()
	include = '#include "manager_cm_pin.inc"'
	anchor = '        new_pin_mismatches = 0;\n        needs_power_cycle = false;'
	if text.count(include) != 1 or text.count(anchor) != 1 or 'native_cm_pin_selftest.inc' in text:
		raise RuntimeError(f'Unexpected native CM test stage: {path}')
	text = text.replace(include, include + '\n#include "native_cm_pin_selftest.inc"')
	text = text.replace(anchor, anchor + '\n        keycore_test_native_cm_pin();')
	path.write_text(text)
	path = stage / 'src/fido/cbor_make_credential.c'
	text = path.read_text()
	include = '#include "crypto_utils.h"'
	anchor = '        dev_state_update(DEV_STATE_CRED_STATE);'
	if text.count(include) != 1 or text.count(anchor) != 1 or 'native_cm_read_selftest.inc' in text:
		raise RuntimeError(f'Unexpected native CM read test stage: {path}')
	text = text.replace(include, include + '\n#include "native_cm_read_selftest.inc"')
	text = text.replace(anchor, anchor + '\n        keycore_test_native_cm_read(cred_idr, (const uint8_t *)rp.id.data, rp.id.len, user.id.data, user.id.len);')
	path.write_text(text)


if __name__ == '__main__':
	parser = argparse.ArgumentParser()
	parser.add_argument('stage', type=Path)
	prepare(parser.parse_args().stage)
