#!/usr/bin/env python3
"""作成済みのKeyCore統合ステージへ予約版Pico専用の試作ポートを追加する。"""
import argparse
import hashlib
from pathlib import Path
import sys

LOW_FLASH_BLOB = '3b6ad9ad10cb60bb22bf8108162603fc5ce2c22e'


def attach(stage):
	# 元の上流ソースではなく、prepare-firmware.pyで作成した統合ステージだけを変更する。
	cmake = stage / 'CMakeLists.txt'
	low = stage / 'pico-keys-sdk/src/fs/low_flash.c'
	usb = stage / 'pico-keys-sdk/src/usb/usb.c'
	if (stage / '.git').exists() or (stage / 'pico-keys-sdk/.git').exists():
		raise ValueError('refuse to modify upstream checkout')
	build, source, raw = cmake.read_text(), usb.read_text(), low.read_bytes()
	blob = hashlib.sha1(b'blob '+str(len(raw)).encode('ascii')+b'\0'+raw).hexdigest()
	if blob != LOW_FLASH_BLOB or '# KeyCore integration' not in build or 'if(KEYCORE_RESERVED_LINKER)' not in build or 'ITF_HID_CONFIG' not in source:
		raise ValueError('unexpected staged upstream source')
	for anchor in ('static void *(*card_locked_func)(void *) = NULL;', 'bool is_busy(void) {', 'queue_t usb_to_card_q = {0};', 'queue_t card_to_usb_q = {0};'):
		if source.count(anchor) != 1:
			raise ValueError('unexpected staged USB source')
	if 'keycore_flash_peer_available' in source or 'KEYCORE_RESERVED_FLASH_PORT' in build:
		raise ValueError('reserved port already attached')
	# 未予約版・外部ボード・他のSoC向けのビルドではリンクさせない。
	build += '''\n# Experimental reserved Flash port (not connected to the save task)
if(NOT KEYCORE_RESERVED_LINKER OR KEYCORE_BOARD_DIR OR NOT PICO_BOARD STREQUAL "pico")
    message(FATAL_ERROR "Reserved Flash port requires the reserved Pico 1 prototype")
endif()
target_link_libraries(pico_fido PRIVATE keycore::storage_journal)
target_compile_definitions(pico_fido PRIVATE KEYCORE_RESERVED_FLASH_PORT=1)
'''
	source += '''\n#if defined(PICO_RP2040) && defined(KEYCORE_RESERVED_FLASH_PORT)
/* Called only from the outer core 0 loop, not from a USB callback. */
bool keycore_flash_peer_available(void) {
    return card_locked_func != NULL && !is_busy() && queue_is_empty(&usb_to_card_q) && queue_is_empty(&card_to_usb_q);
}
#endif
'''
	low_suffix = b'\n#if defined(PICO_RP2040) && defined(KEYCORE_RESERVED_FLASH_PORT)\n#include "flash/reserved_port.inc"\n#endif\n'
	cmake.write_text(build, encoding='utf-8')
	usb.write_text(source, encoding='utf-8')
	low.write_bytes(raw+low_suffix)


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('stage', type=Path)
	a = p.parse_args()
	try:
		attach(a.stage)
	except (OSError, ValueError) as error:
		print(error, file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())
