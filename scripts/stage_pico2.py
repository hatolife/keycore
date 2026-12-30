#!/usr/bin/env python3
"""固定上流の隔離コピーだけにRP2350評価版の保護条件を適用する。"""
import argparse
from pathlib import Path


GUARD = '''if(PICO_RP2350)
    message(FATAL_ERROR "RP2350 requires the OTP-free KeyCore evaluation stage")
endif()'''
EVALUATION = '''if(NOT PICO_RP2350 OR NOT PICO_PLATFORM STREQUAL "rp2350-arm-s" OR NOT PICO_BOARD STREQUAL "pico2"
    OR ENABLE_EMULATION OR ESP_PLATFORM OR KEYCORE_BOARD_DIR OR KEYCORE_RESERVED_LINKER OR NOT KEYCORE_RUNTIME_LINKER
    OR KEYCORE_ENTROPY_EXPERIMENTAL_ROSC OR KEYCORE_MANAGER_NCM_PREVIEW OR KEYCORE_SS44_MANAGER_NCM_PREVIEW
    OR ENABLE_OATH_APP OR ENABLE_OTP_APP OR ENABLE_EDDSA OR ENABLE_PQC
    OR SECURE_BOOT_PKEY OR NOT FORCE_BUTTON_WAIT OR DEBUG_APDU OR KEYCORE_PICO_FIDO_LOCAL_PRESENCE)
    message(FATAL_ERROR "Pico 2 evaluation requires isolated Arm firmware, physical approval and independent stacks")
endif()
# 署名検証だけを使う構成で秘密鍵操作まで取り込まない。
target_compile_options(mbedtls PRIVATE -ffunction-sections -fdata-sections)
target_include_directories(pico_fido PRIVATE "${KEYCORE_ROOT}/platform/rp2350")
target_compile_definitions(pico_fido PRIVATE KEYCORE_PICO2_EVALUATION=1 KEYCORE_ENTROPY_EXPERIMENTAL_TRNG=1
    PICO_RAND_ENTROPY_SRC_TRNG=0 PICO_RAND_SEED_ENTROPY_SRC_TRNG=0)'''


def stage(root, *, board="pico2",ram=False):
	if ram and board!="rp2350ss_fg16":
		raise ValueError("RAM editing requires the FG16 left board")
	if board not in ("pico2","rp2350ss_fg16"):
		raise ValueError("Unknown RP2350 evaluation board")
	sdk = root / 'pico-keys-sdk'
	if (root / '.git').exists() or (sdk / '.git').exists():
		raise ValueError('refuse to modify upstream checkout')
	changes = {}

	def patch(path, old, new, count=1):
		if path.resolve() != root.resolve()/path.relative_to(root):
			raise ValueError(f'Refuse to follow staging symlink: {path}')
		text = changes[path] if path in changes else path.read_text(encoding='utf-8')
		if text.count(old) != count:
			raise ValueError(f'Unexpected Pico 2 source: {path}: {old[:60]}')
		changes[path] = text.replace(old, new)

	cmake = root / 'CMakeLists.txt'
	patch(cmake, GUARD, EVALUATION)
	patch(cmake, 'if(NOT ENABLE_EMULATION AND NOT KEYCORE_ENTROPY_EXPERIMENTAL_ROSC)',
		'if(NOT PICO_RP2350)')
	# OTPはアプリを無効にしても初回起動で書き込まれる。実装と救済コマンドの両方を外す。
	imp = sdk / 'picokeys_sdk_import.cmake'
	patch(imp, '${CMAKE_CURRENT_LIST_DIR}/src/otp/otp_rp2350.c',
		'${KEYCORE_ROOT}/platform/rp2350/otp_disabled.c', 2)
	patch(sdk / 'src/rescue.c', '#if defined(PICO_RP2350) || defined(ESP_PLATFORM)',
		'#if defined(ESP_PLATFORM)', 2)
	patch(imp, '    ${CMAKE_CURRENT_LIST_DIR}/src/rng/hwrng.c\n', '')
	# 上流のSHA256_ALTは単一ハードウェアをblockingで確保する。入れ子でも独立したMbed TLSの標準実装を使う。
	patch(imp, '''    list(APPEND INCLUDES
        ${CMAKE_CURRENT_LIST_DIR}/config/rp2350/alt
    )
    if(TARGET mbedtls)
        target_include_directories(mbedtls PRIVATE
            ${CMAKE_CURRENT_LIST_DIR}/config/rp2350/alt
        )
        target_link_libraries(mbedtls PRIVATE pico_sha256)
    endif()
    list(APPEND PICOKEYS_SOURCES
        ${CMAKE_CURRENT_LIST_DIR}/config/rp2350/alt/sha256_alt.c
    )
    add_compile_definitions(MBEDTLS_SHA256_ALT=1)
    list(APPEND LIBRARIES pico_sha256)''', '')
	# A2のRP2350-E10用ブロックを実容量内の末尾に固定し、末尾2セクタをパーティション外に置く。
	uf2 = '    pico_set_uf2_family(${CMAKE_PROJECT_NAME} "rp2350-arm-s")'
	patch(imp, uf2, uf2+'\n    set_property(TARGET ${CMAKE_PROJECT_NAME} PROPERTY PICOTOOL_EXTRA_UF2_ARGS "--abs-block;0x103fff00")')
	patch(sdk / 'config/rp2350/pt.json', '"size": "3064K"', '"size": "3056K"')
	# 4 MiBの評価基板と固定pt.json専用。容量やパーティションが違う場合には保存領域を推測しない。
	flash = sdk / 'src/fs/low_flash.c'
	patch(flash, ' #include "boot/picobin.h"', ''' #include "boot/picobin.h"
 #include "pico2_flash.h"
 _Static_assert(FLASH_SECTOR_SIZE == KEYCORE_PICO2_SECTOR && XIP_BASE == 0x10000000, "Pico 2 layout");''')
	patch(flash, '        reset_usb_boot(0, 0);', '        panic("Pico 2 partition load failed");')
	patch(flash, '    FLASH_SIZE_BYTES = (1 << rxbuf[3]);', '''    if (rxbuf[3] != 22) { panic("Pico 2 Flash capacity mismatch"); }
    FLASH_SIZE_BYTES = PICO_FLASH_SIZE_BYTES;''')
	patch(flash, '''    if (rc != 3) {
        data_start_addr = (FLASH_SIZE_BYTES >> 1);
        data_end_addr = FLASH_SIZE_BYTES;
    } else {''', '''    if (rc != 3) {
        panic("Missing Pico 2 data partition");
    } else {''')
	patch(flash, '''        if (data_end_addr > FLASH_SIZE_BYTES) {
            data_end_addr = FLASH_SIZE_BYTES;
        }''', '''        if (data_start_addr != KEYCORE_PICO2_DATA_START - XIP_BASE || data_end_addr != KEYCORE_PICO2_DATA_END - XIP_BASE) {
            panic("Unexpected Pico 2 data partition");
        }''')
	patch(flash, '    data_end_addr -= 2 * FLASH_SECTOR_SIZE;', '')
	# 複数ページの途中まで進めない。消去・プログラム直前にもキャッシュ上の範囲を再検査する。
	program = 'int flash_program_block(uintptr_t addr, const_byte_array_t data) {'
	patch(flash, program, program+'''
    if (!keycore_pico2_data_range(addr, data.len)) { return PICOKEYS_ERR_MEMORY_FATAL; }''')
	erase = 'int flash_erase_page(uintptr_t addr, size_t page_size) {'
	patch(flash, erase, erase+'''
    if (!keycore_pico2_sectors(addr, page_size ? page_size : FLASH_SECTOR_SIZE)) { return PICOKEYS_ERR_MEMORY_FATAL; }''')
	ready = '                if (flash_pages[r].ready == true) {'
	patch(flash, ready, ready+'''
                    if (!keycore_pico2_sectors(flash_pages[r].address, FLASH_SECTOR_SIZE)) {
                        panic("Invalid Pico 2 write range");
                    }''')
	erasing = '                else if (flash_pages[r].erase == true) {'
	patch(flash, erasing, erasing+'''
                    size_t bytes = flash_pages[r].page_size ? flash_pages[r].page_size : FLASH_SECTOR_SIZE;
                    if (!keycore_pico2_sectors(flash_pages[r].address, bytes)) {
                        panic("Invalid Pico 2 erase range");
                    }''')
	patch(flash, 'flash_pages[r].page_size ? ((int) (flash_pages[r].page_size / FLASH_SECTOR_SIZE)) * FLASH_SECTOR_SIZE : FLASH_SECTOR_SIZE', 'bytes')
	patch(flash, '''                        printf("WARN: FLASH LOCKOUT END TIMEOUT\\n");
                        continue;''', '                        panic("Pico 2 Flash lockout release failed");', 2)
	# BOOTSELはQSPIのCSを一時解放する。core1を止められなければサンプルを採らず要求を取り消す。
	button = sdk / 'src/button.c'
	at = '        if ((int32_t)(now - next_button_poll_ms) >= 0) {'
	patch(button, at, at+'''
            if (!multicore_lockout_start_timeout_us(1000)) { cancel_button = true; break; }
            const bool pressed = picok_board_button_read();
            if (!multicore_lockout_end_timeout_us(1000)) { panic("Pico 2 BOOTSEL lockout release failed"); }''')
	patch(button, 'picok_board_button_read(), now);', 'pressed, now);')
	patch(button, '        multicore_lockout_end_timeout_us(1000);',
		'        if (!multicore_lockout_end_timeout_us(1000)) { panic("Pico 2 BOOTSEL lockout release failed"); }')
	# 試験版のUSB給電予算は100 mA。上流の2 mAや未実装のリモートウェイクを申告しない。
	desc = sdk/'src/usb/usb_descriptors.c'
	patch(desc,'#define MAX_USB_POWER       2','#define MAX_USB_POWER       100')
	patch(desc,'USB_CONFIG_ATT_ONE | TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP','USB_CONFIG_ATT_ONE')
	patch(sdk/'src/usb/hid/hid.c','        tud_remote_wakeup();','        return;')
	if board=="rp2350ss_fg16":
		from stage_fg16 import select_fg16
		select_fg16(root,patch,changes,ram=ram)
	else:
		# 同じ区画表の2構成を、署名されるSDKのBinary Infoでも区別する。
		integrated = 'add_subdirectory("${KEYCORE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/keycore")' in changes[cmake]
		name = 'keycore_pico2_integrated' if integrated else 'keycore_pico2_minimal'
		patch(cmake,EVALUATION,EVALUATION+f'\npico_set_program_name(pico_fido "{name}")')
	for path,text in changes.items():
		path.write_text(text, encoding='utf-8')


if __name__ == '__main__':
	parser = argparse.ArgumentParser(description=__doc__)
	parser.add_argument('root', type=Path)
	parser.add_argument('--board',choices=('pico2','rp2350ss_fg16'),default='pico2')
	parser.add_argument('--ram',action='store_true')
	args=parser.parse_args()
	stage(args.root,board=args.board,ram=args.ram)
