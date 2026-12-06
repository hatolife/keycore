#!/usr/bin/env python3
"""作成済みのKeyCore統合ステージへ予約版の試作ポートを追加する。"""
import argparse
import hashlib
from pathlib import Path
import sys

LOW_FLASH_BLOB = '3b6ad9ad10cb60bb22bf8108162603fc5ce2c22e'


def attach(stage, ss44_restore=False, manager_ncm=False):
	# 元の上流ソースではなく、prepare-firmware.pyで作成した統合ステージだけを変更する。
	cmake = stage / 'CMakeLists.txt'
	low = stage / 'pico-keys-sdk/src/fs/low_flash.c'
	usb = stage / 'pico-keys-sdk/src/usb/usb.c'
	main = stage / 'pico-keys-sdk/src/main.c'
	if (stage / '.git').exists() or (stage / 'pico-keys-sdk/.git').exists():
		raise ValueError('refuse to modify upstream checkout')
	build, source, raw, entry = cmake.read_text(), usb.read_text(), low.read_bytes(), main.read_text()
	blob = hashlib.sha1(b'blob '+str(len(raw)).encode('ascii')+b'\0'+raw).hexdigest()
	if manager_ncm and (not ss44_restore or 'SS44 Manager NCM evaluation' not in build or 'ITF_HID_CONFIG' in source):
		raise ValueError('unexpected SS44 NCM stage')
	if blob != LOW_FLASH_BLOB or '# KeyCore integration' not in build or 'if(KEYCORE_RESERVED_LINKER)' not in build or (not manager_ncm and 'ITF_HID_CONFIG' not in source):
		raise ValueError('unexpected staged upstream source')
	for anchor in ('static void *(*card_locked_func)(void *) = NULL;', 'bool is_busy(void) {', 'queue_t usb_to_card_q = {0};', 'queue_t card_to_usb_q = {0};'):
		if source.count(anchor) != 1:
			raise ValueError('unexpected staged USB source')
	if entry.count('    low_flash_init();') != 1 or entry.count('void execute_tasks(void);') != 1 or 'keycore_keyboard_task();' not in entry:
		raise ValueError('unexpected staged main source')
	if 'keycore_flash_peer_available' in source or 'KEYCORE_RESERVED_FLASH_PORT' in build or 'keycore_flash_boot_restore' in entry:
		raise ValueError('reserved port already attached')
	# 未予約版・未対応ボード・他のSoC向けのビルドではリンクさせない。
	build += '''\n# Experimental reserved Flash port (writes require explicit opt-in)
if(NOT KEYCORE_RESERVED_LINKER OR KEYCORE_BOARD_DIR OR NOT PICO_BOARD STREQUAL "pico")
    message(FATAL_ERROR "Reserved Flash port requires the reserved Pico 1 prototype")
endif()
target_link_libraries(pico_fido PRIVATE keycore::storage_journal)
target_compile_definitions(pico_fido PRIVATE KEYCORE_RESERVED_FLASH_PORT=1)
if(KEYCORE_EXPERIMENTAL_SAVE_WRITE AND NOT KEYCORE_EXPERIMENTAL_USB_COMPLETION)
    message(FATAL_ERROR "Save write requires experimental USB completion")
endif()
if(KEYCORE_EXPERIMENTAL_USB_COMPLETION)
    file(READ "${PICO_TINYUSB_PATH}/src/device/usbd.c" keycore_tinyusb_source)
    if(NOT keycore_tinyusb_source MATCHES "keycore_usb_stamp_event")
        message(FATAL_ERROR "USB completion requires staged TinyUSB")
    endif()
    unset(keycore_tinyusb_source)
    target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/auth/usb_save_hooks.cpp")
    target_compile_definitions(pico_fido PRIVATE KEYCORE_USB_SAVE_PREVIEW=1)
    if(KEYCORE_EXPERIMENTAL_SAVE_WRITE)
        target_compile_definitions(pico_fido PRIVATE KEYCORE_USB_SAVE_WRITE=1)
    endif()
endif()
'''
	if ss44_restore:
		build = build.replace('if(NOT KEYCORE_RESERVED_LINKER OR KEYCORE_BOARD_DIR OR NOT PICO_BOARD STREQUAL "pico")','if(NOT KEYCORE_RESERVED_LINKER OR NOT KEYCORE_BOARD_DIR OR NOT KEYCORE_EXTERNAL_RAM_CONFIG OR NOT KEYCORE_SPLIT_RAW_EVIDENCE OR NOT PICO_BOARD STREQUAL "waveshare_rp2040_zero" OR KEYCORE_EXPERIMENTAL_USB_COMPLETION OR KEYCORE_EXPERIMENTAL_SAVE_WRITE)',1)
		build = build.replace('Reserved Flash port requires the reserved Pico 1 prototype','SS44 restore requires reserved guarded RAM configuration',1)
	source += '''\n#if defined(PICO_RP2040) && defined(KEYCORE_RESERVED_FLASH_PORT)
#include "flash/reserved_port.h"
/* Called only from the outer core 0 loop, not from a USB callback. */
bool keycore_flash_peer_available(void) {
    return card_locked_func != NULL && !is_busy() && queue_is_empty(&usb_to_card_q) && queue_is_empty(&card_to_usb_q);
}
#endif
'''
	low_suffix = b'\n#if defined(PICO_RP2040) && defined(KEYCORE_RESERVED_FLASH_PORT)\n#include "flash/reserved_port.inc"\n#endif\n'
	entry = entry.replace('void execute_tasks(void);', '#if defined(KEYCORE_RESERVED_FLASH_PORT)\n#include "flash/reserved_port.h"\nextern bool keycore_restore_at_boot(void);\n#endif\nvoid execute_tasks(void);', 1)
	entry = entry.replace('    low_flash_init();', '    low_flash_init();\n#if defined(KEYCORE_RESERVED_FLASH_PORT)\n    (void)keycore_flash_boot_restore(keycore_restore_at_boot);\n#endif', 1)
	# 保存実行は認証待ちからも呼ばれるexecute_tasksではなく外側ループに置く。
	if entry.count('        button_task();') != 1 or 'keycore_save_outer_task' in entry:
		raise ValueError('unexpected outer loop')
	entry = entry.replace('void execute_tasks(void);', '#ifdef KEYCORE_USB_SAVE_PREVIEW\nextern void keycore_save_outer_task(void);\n#endif\nvoid execute_tasks(void);', 1)
	entry = entry.replace('        button_task();', '        button_task();\n#ifdef KEYCORE_USB_SAVE_PREVIEW\n        keycore_save_outer_task();\n#endif', 1)
	cmake.write_text(build, encoding='utf-8')
	usb.write_text(source, encoding='utf-8')
	low.write_bytes(raw+low_suffix)
	main.write_text(entry, encoding='utf-8')


def main():
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('stage', type=Path)
	p.add_argument('--ss44-restore', action='store_true')
	p.add_argument('--manager-ncm', action='store_true')
	a = p.parse_args()
	try:
		attach(a.stage, a.ss44_restore, a.manager_ncm)
	except (OSError, ValueError) as error:
		print(error, file=sys.stderr)
		return 1
	return 0


if __name__ == '__main__':
	sys.exit(main())
