#!/usr/bin/env python3
"""隔離したPico 1読取り専用Manager評価版の上流ステージを構成する。"""
import argparse
from pathlib import Path


def replace_once(text, old, new):
	if text.count(old) != 1:
		raise ValueError('unexpected Manager stage anchor: '+old)
	return text.replace(old,new,1)


def stage(root, ss44=False, auto_start=False, gpio_diagnostic=False):
	if (ss44 and (auto_start or gpio_diagnostic)) or (auto_start and gpio_diagnostic):
		raise ValueError('diagnostic modes are mutually exclusive and limited to the isolated Pico build')
	sdk = root/'pico-keys-sdk'
	cmake = root/'CMakeLists.txt'
	usb = sdk/'src/usb/usb.c'
	desc = sdk/'src/usb/usb_descriptors.c'
	main = sdk/'src/main.c'
	led = sdk/'src/led/led.c'
	lwip = sdk/'src/usb/lwip/lwipopts.h'
	files = {p:p.read_text() for p in (cmake,usb,desc,main,lwip)}
	if not ss44:
		files[led] = led.read_text()
	if 'ITF_HID_CONFIG' in files[usb] or 'desc_hid_report_config' in files[desc] or 'enabled_usb_itf = PHY_USB_ITF_HID | PHY_USB_ITF_KB | PHY_USB_ITF_LWIP;' not in files[usb]:
		raise ValueError('Manager NCM requires its isolated integrated stage')
	# CMake変数は有効にせず、USBドライバーの定義とlwIPだけを選択する。上流REST/TLS等はリンクしない。
	guard = '''if(USB_ITF_LWIP OR NOT KEYCORE_MANAGER_NCM_PREVIEW OR NOT KEYCORE_ENTROPY_EXPERIMENTAL_ROSC OR KEYCORE_BOARD_DIR OR KEYCORE_RESERVED_LINKER OR NOT PICO_BOARD STREQUAL "pico")
    message(FATAL_ERROR "Manager NCM preview requires isolated Pico 1 entropy evaluation; upstream REST is forbidden")
endif()
add_compile_definitions(USB_ITF_LWIP=1 KEYCORE_MANAGER_NCM_PREVIEW=1)
include(pico-keys-sdk/picokeys_sdk_import.cmake)'''
	if ss44:
		guard = '''if(USB_ITF_LWIP OR KEYCORE_MANAGER_NCM_PREVIEW OR NOT KEYCORE_SS44_MANAGER_NCM_PREVIEW OR KEYCORE_ENTROPY_EXPERIMENTAL_ROSC OR NOT KEYCORE_BOARD_DIR OR NOT KEYCORE_RESERVED_LINKER OR NOT KEYCORE_SS44_HISTORY48_PREVIEW OR NOT KEYCORE_SS44_FIDO_LOCAL_PRESENCE OR NOT KEYCORE_SS44_CONFIG_APPROVAL_SOURCE STREQUAL "matrix" OR NOT KEYCORE_SS44_CONFIG_APPROVAL_STYLE STREQUAL "operation" OR NOT PICO_BOARD STREQUAL "waveshare_rp2040_zero")
    message(FATAL_ERROR "SS44 Manager NCM requires isolated history48 and matrix operation approval; upstream REST is forbidden")
endif()
add_compile_definitions(USB_ITF_LWIP=1 SS44_MANAGER_NCM_PREVIEW=1)
include(pico-keys-sdk/picokeys_sdk_import.cmake)'''
	files[cmake] = replace_once(files[cmake], 'include(pico-keys-sdk/picokeys_sdk_import.cmake)', guard)
	addition = '''
# KeyCore Manager Basic read-only NCM evaluation
if(NOT TARGET pico_lwip OR NOT TARGET pico_lwip_nosys)
    message(FATAL_ERROR "Pinned Pico SDK lwIP unavailable")
endif()
file(READ "${PICO_TINYUSB_PATH}/src/class/net/ncm_device.c" keycore_ncm_driver)
if(NOT keycore_ncm_driver MATCHES "keycore_ncm_alternate" OR NOT keycore_ncm_driver MATCHES "keycore_ncm_reset")
    message(FATAL_ERROR "Manager NCM requires staged TinyUSB lifecycle hooks")
endif()
target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/examples/pico/manager_ncm_preview.cpp")
# GP1を物理設定操作に使用するため、UART標準入出力を無効にする。
pico_enable_stdio_uart(pico_fido 0)
target_include_directories(pico_fido PRIVATE "${KEYCORE_ROOT}/platform/rp2040" "${CMAKE_CURRENT_SOURCE_DIR}/pico-keys-sdk/src/usb/lwip")
# 管理待受を停止した後もTCPのTIME_WAITを維持して再開できるようにする。
target_compile_definitions(pico_fido PRIVATE SO_REUSE=1)
target_link_libraries(pico_fido PRIVATE pico_lwip pico_lwip_nosys pico_unique_id)
'''
	if ss44:
		addition = addition.replace('# KeyCore Manager Basic read-only NCM evaluation', '# SS44 Manager NCM evaluation').replace('target_sources(pico_fido PRIVATE "${KEYCORE_ROOT}/examples/pico/manager_ncm_preview.cpp")\n# GP1を物理設定操作に使用するため、UART標準入出力を無効にする。\npico_enable_stdio_uart(pico_fido 0)\n', '')
	if auto_start:
		addition += '\n# 短絡操作なしの明示診断版。通常版とSS44には適用しない。\ntarget_compile_definitions(pico_fido PRIVATE KEYCORE_MANAGER_NCM_AUTO_START=1)\n'
	if gpio_diagnostic:
		addition += '\n# 物理操作必須の診断版。自動入場は無効。\ntarget_compile_definitions(pico_fido PRIVATE KEYCORE_MANAGER_NCM_GPIO_DIAGNOSTIC=1)\n'
	files[cmake] += addition
	if not ss44:
		files[led] = replace_once(files[led], 'static uint32_t led_mode = MODE_NOT_MOUNTED;', 'static uint32_t led_mode = MODE_NOT_MOUNTED;\nextern unsigned keycore_manager_preview_led_status(void);')
		files[led] = replace_once(files[led], '    uint8_t state = led_state;', '''    // 診断コードは2Hzの点滅列と、最終点灯後1000msの消灯で区切る。
    static unsigned manager_status = 0;
    static uint32_t manager_start_ms = 0;
    if (led_mode == MODE_MOUNTED || led_mode == MODE_NOT_MOUNTED) {
        const unsigned status = keycore_manager_preview_led_status();
        if (status >= 1u && status <= 9u) {
            if (manager_status != status) {
                manager_status = status;
                manager_start_ms = now;
            }
            const uint32_t pulse_span = (status - 1u) * 500u + 250u;
            const uint32_t period = pulse_span + 1000u;
            const uint32_t phase = (now - manager_start_ms) % period;
            const bool on = status == 9u || (phase < pulse_span && phase % 500u < 250u);
            led_driver->set_color(on ? LED_COLOR_GREEN : LED_COLOR_OFF, on ? MAX_BTNESS : 0, on ? 1.0f : 0.0f);
            start_ms = stop_ms = now;
            return;
        }
    }
    manager_status = 0;
    uint8_t state = led_state;''')
	# NCMは制御とデータの2インターフェースを使用する。文字列は制御側に割り当てる。
	files[usb] = replace_once(files[usb], '        ITF_LWIP = ITF_TOTAL++;', '        ITF_LWIP = ITF_TOTAL++;\n        ++ITF_TOTAL;')
	files[usb] = replace_once(files[usb], 'string_desc_itf[ITF_TOTAL - 1] = string_desc_arr[10];', 'string_desc_itf[ITF_LWIP] = string_desc_arr[10];')
	files[desc] = replace_once(files[desc], '.bDeviceClass       = 0x00,\n    .bDeviceSubClass    = 0,\n    .bDeviceProtocol    = 0,', '.bDeviceClass       = 0xEF,\n    .bDeviceSubClass    = 0x02,\n    .bDeviceProtocol    = 0x01,')
	# MAC文字列は12桁だけ返し、共通文字列処理による"MAC"の追記を防ぐ。
	files[desc] = replace_once(files[desc], '''                _desc_str[1 + chr_count++] = "0123456789ABCDEF"[(tud_network_mac_address[i] >> 0) & 0xf];
            }
#endif''', '''                _desc_str[1 + chr_count++] = "0123456789ABCDEF"[(tud_network_mac_address[i] >> 0) & 0xf];
            }
            _desc_str[0] = (TUSB_DESC_STRING << 8) | (2 * chr_count + 2);
            return _desc_str;
#endif''')
	# デフォルトnetifを設定しないため、TCPのnetif index検索に通常の一覧が必要になる。
	files[lwip] = replace_once(files[lwip], '#define LWIP_SINGLE_NETIF               1', '#define LWIP_SINGLE_NETIF               0')
	files[main] = replace_once(files[main], '    rest_task();\n', '')
	for path, text in files.items():
		path.write_text(text)


if __name__ == '__main__':
	p = argparse.ArgumentParser(description=__doc__)
	p.add_argument('stage',type=Path)
	p.add_argument('--ss44',action='store_true')
	p.add_argument('--auto-start',action='store_true')
	p.add_argument('--gpio-diagnostic',action='store_true')
	a=p.parse_args()
	stage(a.stage,a.ss44,a.auto_start,a.gpio_diagnostic)
