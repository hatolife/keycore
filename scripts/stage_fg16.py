"""0126。0120の保護条件を固定のSSS44左専用に絞り込む。"""
import json


def select_fg16(root,patch,changes,*,ram=False):
	# 既に共通処理で読込み・実体パス確認済みのファイルだけ区間置換を許す。
	def section(path,start,stop,new):
		text = changes[path]
		if text.count(start)!=1 or (stop and text.count(stop)!=1):
			raise ValueError(f'Unexpected FG16 section: {path}: {start}')
		i = text.index(start)
		j = text.index(stop,i) if stop else len(text)
		patch(path,text[i:j],new)

	cmake = root/'CMakeLists.txt'
	sdk = root/'pico-keys-sdk'
	imp = sdk/'picokeys_sdk_import.cmake'
	header = '${KEYCORE_ROOT}/examples/sss44/boards'
	patch(cmake,'        include(pico_sdk_import.cmake)',
		f'        set(PICO_BOARD_HEADER_DIRS "{header}")\n        include(pico_sdk_import.cmake)')
	patch(imp,'${PICO_SDK_PATH}/src/boards/include/boards/${PICO_BOARD}.h','"'+header+'/rp2350ss_fg16.h"')
	patch(cmake,'NOT PICO_BOARD STREQUAL "pico2"',
		'NOT PICO_BOARD STREQUAL "rp2350ss_fg16" OR NOT PICO_SDK_VERSION_STRING STREQUAL "2.1.1"')
	patch(cmake,'Pico 2 evaluation requires','FG16 evaluation requires')
	patch(cmake,'KEYCORE_PICO2_EVALUATION=1','KEYCORE_FG16_EVALUATION=1')
	section(cmake,'add_subdirectory("${KEYCORE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/keycore")',
		'if(KEYCORE_RUNTIME_LINKER)','''set(KEYCORE_MODULES "debounce;matrix;split;keyboard_hid;dynamic_keymap;configuration" CACHE STRING "" FORCE)
add_subdirectory("${KEYCORE_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}/keycore")
set(split_pio "${KEYCORE_ROOT}/platform/rp2040")
target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/examples/sss44/auth_keyboard.cpp")
target_include_directories(pico_fido PRIVATE "${split_pio}")
pico_generate_pio_header(pico_fido "${split_pio}/half_duplex.pio")
target_link_libraries(pico_fido PRIVATE hardware_pio keycore::matrix keycore::split keycore::keyboard_hid keycore::configuration)
pico_enable_stdio_usb(pico_fido 0)
pico_enable_stdio_uart(pico_fido 0)
pico_set_program_name(pico_fido "sss44_auth_left")
pico_set_program_description(pico_fido "KeyCore FG16 16MiB authentication evaluation only")
''')
	# Pico 2のデータ区画を拡張しない。上位12 MiBを閉じ、最後の2セクタだけをE10用に残す。
	patch(imp,'--abs-block;0x103fff00','--abs-block;0x10ffff00')
	pt = sdk/'config/rp2350/pt.json'
	table = json.loads(changes[pt])
	table['unpartitioned']['permissions'] = {'secure':'','nonsecure':'','bootloader':'w'}
	table['partitions'].append({'name':'KeyCore Reserved','id':3,'start':'4088K','size':'12288K',
		'families':['data'],'permissions':{'secure':'','nonsecure':'','bootloader':''},
		'ignored_during_arm_boot':True,'ignored_during_riscv_boot':True})
	patch(pt,changes[pt],json.dumps(table,indent=2)+'\n')
	flash = sdk/'src/fs/low_flash.c'
	patch(flash,'if (rxbuf[3] != 22) { panic("Pico 2 Flash capacity mismatch"); }',
		'if (rxbuf[1] != 0xef || rxbuf[2] != 0x40 || rxbuf[3] != 0x18) { panic("FG16 Flash mismatch"); }')
	patch(flash,'Pico 2','FG16',changes[flash].count('Pico 2'))
	# GP25はVBUS。以前の機種の設定でLED・UART・QSPIボタンを駆動しない。
	main = sdk/'src/main.c'
	patch(main,'extern void keycore_keyboard_task(void);',
		'extern bool keycore_fg16_setup(void);\nextern void keycore_keyboard_task(void);')
	patch(main,'    serial_init();','''    if (!keycore_fg16_setup()) { return 1; }
    serial_init();''')
	patch(main,'    board_init();\n    stdio_init_all();','')
	patch(main,'        button_task();','')
	led = sdk/'src/led/led.c'
	patch(led,'    // Guess default driver','    // FG16')
	section(led,'    // FG16','    led_driver->init();','')
	section(imp,'if(ESP_PLATFORM)\n    list(APPEND PICOKEYS_SOURCES\n        ${CMAKE_CURRENT_LIST_DIR}/src/led/led_neopixel.c',
		'if(NOT ENABLE_EMULATION AND NOT APPLE)','')
	button = sdk/'src/button.c'
	section(button,'#ifdef ESP_PLATFORM\nstatic bool picok_board_button_read(void)',
		'volatile uint32_t button_pressed_duration','')
	section(button,'            if (!multicore_lockout_start_timeout_us(1000)) { cancel_button = true; break; }',
		'            accepted = result == 1;', '''            if (cancel_button) { break; }
            int result = keycore_presence_poll(false, now);
''')
	section(button,'#if defined(SS44_FIDO_LOCAL_PRESENCE) || defined(KEYCORE_PICO_FIDO_LOCAL_PRESENCE)',
		'    led_set_mode(led_mode);','    keycore_presence_end_at(timeout ? 1 : cancel_button ? 2 : 0, board_millis());\n')
	section(button,'#if defined(SS44_CONFIG_APPROVAL_SOURCE) && SS44_CONFIG_APPROVAL_SOURCE == 2\nextern void keycore_ss44_config_bootsel_sample',None,'')
	hid = sdk/'src/usb/hid/hid.c'
	patch(hid,'extern uint16_t keycore_config_get(', 'extern uint16_t keycore_keyboard_get(uint8_t*, uint16_t);\nextern uint16_t keycore_config_get(')
	patch(hid,'        return keycore_config_get(buffer, reqlen);','''        return keycore_config_get(buffer, reqlen);
    }
    if (itf == ITF_HID_KB) {
        if (report_id != 0 || report_type != HID_REPORT_TYPE_INPUT) { return 0; }
        return keycore_keyboard_get(buffer, reqlen);''')
	patch(hid,'    // This example doesn\'t use multiple report and report ID',
		"    if (itf == ITF_HID_KB) { return; }\n    // This example doesn't use multiple report and report ID")
	# デバイス鍵の保護付き移行は維持する。保守用APDUと遠隔再起動は登録しない。
	patch(sdk/'src/rescue.c','    register_app(rescue_select, rescue_aid);','    (void)rescue_select;')
	patch(root/'src/fido/management.c','    register_app(man_select, man_aid);','    (void)man_select;')
	patch(sdk/'src/fs/phy.c','    return phy_load();','    return PICOKEYS_OK;')
	usb = sdk/'src/usb/usb.c'
	patch(usb,'''#ifdef PICO_PLATFORM
            else if (m == EV_RESET) {
                usb_secure_reboot_now();
            }
#endif''','')
	section(usb,'#ifdef PICO_PLATFORM\nextern char __end__, __HeapLimit;','uint32_t timeout = 0;','')
	patch(root/'src/fido/fido.c','    queue_try_add(&card_to_usb_q, &val);',
		'    if (!queue_try_add(&card_to_usb_q, &val)) { return 2; }')
	patch(usb,'                queue_try_add(&usb_to_card_q, &flag);',
		'                if (!queue_try_add(&usb_to_card_q, &flag)) { panic("FG16 presence queue full"); }')
	# キーボードには設定用のFeature Reportを残さない。0124と同じ8 BのBoot Keyboard入力を使う。
	desc = sdk/'src/usb/usb_descriptors.c'
	patch(desc,'TUD_HID_REPORT_DESC_KEYBOARD(HID_USAGE_PAGE(HID_USAGE_DESKTOP_KEYBOARD), HID_USAGE_MIN(0), HID_USAGE_MAX_N(255,2), HID_LOGICAL_MIN(0), HID_LOGICAL_MAX_N(255, 2), HID_REPORT_COUNT(8), HID_REPORT_SIZE(8), HID_FEATURE( HID_DATA | HID_VARIABLE | HID_ABSOLUTE),)',
		'TUD_HID_REPORT_DESC_KEYBOARD()')
	patch(desc,'ITF_KEYBOARD + 6, HID_ITF_PROTOCOL_NONE','ITF_KEYBOARD + 6, HID_ITF_PROTOCOL_KEYBOARD')
	patch(desc,'EPNUM_HID_KB, 16, 5','EPNUM_HID_KB, 8, 5')

	if ram:
		# 読取り専用の0126とはリンク対象もpicotoolの識別名も分ける。
		patch(cmake,'KEYCORE_FG16_EVALUATION=1','KEYCORE_FG16_EVALUATION=1 KEYCORE_FG16_RAM_EVALUATION=1')
		patch(cmake,'split;keyboard_hid;dynamic_keymap;configuration" CACHE',
			'split;keyboard_hid;dynamic_keymap;configuration;layer;tap_hold;tap_dance" CACHE')
		patch(cmake,'hardware_pio keycore::matrix','hardware_pio keycore::layer keycore::tap_dance keycore::matrix')
		patch(cmake,'"sss44_auth_left"','"sss44_ram_left"')
		patch(cmake,'16MiB authentication evaluation only','16MiB RAM editing evaluation only')
		# 同じコアの受信処理で、パケットを解釈する前に許可と未確定の取引を破棄する。
		patch(hid,'extern void keycore_config_set(','''extern void keycore_fg16_ctap_received(void);
extern void keycore_config_set(''')
		patch(hid,'    if (itf == ITF_HID_KB) { return; }','''    if (itf == ITF_HID_KB) { return; }
    if (itf == ITF_HID_CTAP) { keycore_fg16_ctap_received(); }''')
		cb = 'void tud_hid_report_complete_cb(uint8_t instance, uint8_t const *report, uint16_t len) {'
		patch(hid,cb,'''extern void keycore_fg16_complete(const uint8_t *, uint16_t);
bool keycore_fg16_ctap_idle(void);
bool keycore_fg16_ctap_idle(void) {
    return ITF_HID_CTAP < 3 && !is_busy() && !is_req_button_pending() && !msg_packet.len &&
        !keycore_hid_assembled && !keycore_hid_borrowed && !keycore_apdu_response_pending() &&
        !send_buffer_size[ITF_HID_CTAP] && last_write_result[ITF_HID_CTAP] != WRITE_PENDING &&
        hid_tx[ITF_HID_CTAP].r_ptr == hid_tx[ITF_HID_CTAP].w_ptr;
}
'''+cb+'''
    if (instance == ITF_HID_KB) { keycore_fg16_complete(report, len); return; }''')
